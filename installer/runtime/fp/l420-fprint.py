#!/usr/bin/python3 -I
import dbus, dbus.service as svc, dbus.mainloop.glib, pwd
from gi.repository import GLib
from time import monotonic

# Only explicit capture-quality notices are retryable. Do not retry a
# completed non-match, cancellation, hardware error or stale notification.
RETRY={
    'The finger pressing time is too short':'verify-too-fast',
    'The fingerprint image is too bad, Please press your finger again':'verify-retry-scan',
    'Please press your finger again':'verify-remove-and-retry',
}

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus=dbus.SystemBus()
name='net.reactivated.Fprint'
device=name+'.Device'
props='org.freedesktop.DBus.Properties'
path='/net/reactivated/Fprint/Device/0'
finger='right-index-finger' # virtual slot only
bioName='org.ukui.Biometric'
def fail(kind='PermissionDenied'):
    raise dbus.DBusException(kind,name=name+'.Error.'+kind)
def backend():
    owner=bus.get_name_owner(bioName)
    if bus.get_unix_user(owner)!=0: fail()
    return dbus.Interface(bus.get_object(owner,'/org/ukui/Biometric',introspect=False),bioName)
class Manager(svc.Object):
    @svc.method(name+'.Manager','','ao')
    def GetDevices(self): return [path]
    @svc.method(name+'.Manager','','o')
    def GetDefaultDevice(self): return path
class Sensor(svc.Object):
    owner=None
    token=None
    driver=None
    def config(self):
        return {'name':dbus.String('L420 power key'),'scan-type':dbus.String('press'),'num-enroll-stages':dbus.Int32(1),'finger-present':dbus.Boolean(False),'finger-needed':dbus.Boolean(self.token is not None)}
    @svc.method(props,'ss','v')
    def Get(self,iface,key): return self.config()[key]
    @svc.method(props,'s','a{sv}')
    def GetAll(self,iface): return self.config()
    @svc.signal(device,'s')
    def VerifyFingerSelected(self,f): pass
    @svc.signal(device,'sb')
    def VerifyStatus(self,result,done): pass
    def slot(self,user,sender):
        uid=bus.get_unix_user(sender)
        if uid not in (0,1000) or user not in ('@LOGIN@','') or (not user and uid!=1000): return False
        if pwd.getpwnam('@LOGIN@').pw_uid!=1000: return False
        count,rows=backend().GetFeatureList(100,1000,0,-1,timeout=4)
        return count>0 and any(tuple(r)==(1000,0,'gdxfp',0,'power-key') for r in rows)
    @svc.method(device,'s','as',sender_keyword='sender')
    def ListEnrolledFingers(self,user,sender=None):
        if self.owner and sender==self.owner: return [finger]
        if not self.slot(user,sender):fail('NoEnrolledPrints')
        return [finger]
    @svc.method(device,'s','',sender_keyword='sender')
    def Claim(self,user,sender=None):
        if bus.get_unix_user(sender)!=0 or user!='@LOGIN@':fail()
        if self.owner:fail('AlreadyInUse')
        if not self.slot(user,sender):fail('NoEnrolledPrints')
        self.owner=sender
        print('claimed',flush=True)
    def check(self,sender):
        if not self.owner or self.owner!=sender:fail('ClaimDevice')
    @svc.method(device,'s','',sender_keyword='sender')
    def VerifyStart(self,which,sender=None):
        self.check(sender)
        if self.token or which not in ('any',finger):fail('AlreadyInUse')
        self.driver=backend()
        self.deadline=monotonic()+30
        self.retries=0
        self.VerifyFingerSelected(which)
        self.begin(sender)

    retry_timer=0
    in_flight=False
    def begin(self,sender):
        token=self.token=object()
        try:
            before=self.driver.UpdateStatus(100,timeout=2)
            left=self.deadline-monotonic()
            if left<=0:
                self.finish('verify-unknown-error')
                return
            self.in_flight=True
            self.driver.Verify(100,1000,0,timeout=left,
                reply_handler=lambda rc:self.result(sender,token,before,rc),
                error_handler=lambda err:self.result(sender,token,before,None))
        except dbus.DBusException:
            self.stop()
            self.finish('verify-unknown-error')

    def finish(self,status):
        self.token=None
        print(status,flush=True)
        self.VerifyStatus(status,True)

    def result(self,sender,token,before,rc):
        if self.token is not token or self.owner!=sender or not self.in_flight:return
        if rc is None:
            self.stop()
            self.finish('verify-unknown-error')
            return
        self.in_flight=False
        status='verify-unknown-error'
        try:
            state=self.driver.UpdateStatus(100,timeout=2)
            fresh=tuple(state[8:10])>tuple(before[8:10])
            if rc==0 and state[3]==0 and state[4]==300 and fresh:
                status='verify-match'
            elif rc==-1:
                status='verify-no-match'
            elif rc==-2:
                message,sec,usec=self.driver.GetNotifyMesg(100,timeout=2)
                if message=='Fingerprint identify failed':
                    status='verify-no-match'
                elif (state[3]==0 and state[4] not in (300,302,303)
                      and (sec,usec)==tuple(state[10:12])>tuple(before[10:12])
                      and message in RETRY and self.retries<2
                      and monotonic()+1 < self.deadline):
                    self.retries+=1
                    def restart():
                        if self.token is token and self.owner==sender:
                            self.retry_timer=0
                            self.begin(sender)
                        return False
                    self.retry_timer=GLib.timeout_add(350,restart)
                    print(RETRY[message],flush=True)
                    self.VerifyStatus(RETRY[message],False)
                    return
            if status=='verify-unknown-error':
                print('Verification stopped: rc=%d device=%d result=%d notify=%d' %
                      (rc,state[3],state[4],state[5]),flush=True)
        except (dbus.DBusException,IndexError,TypeError,ValueError):
            status='verify-unknown-error'
        self.finish(status)

    def stop(self):
        self.token=None
        if self.retry_timer:
            GLib.source_remove(self.retry_timer)
            self.retry_timer=0
        if self.in_flight:
            self.in_flight=False
            try:
                self.driver.StopOps(100,3,timeout=5,reply_handler=lambda *args:None,error_handler=lambda err:None)
            except dbus.DBusException:
                pass
    @svc.method(device,'','',sender_keyword='sender')
    def VerifyStop(self,sender=None):
        self.check(sender)
        self.stop()
    @svc.method(device,'','',sender_keyword='sender')
    def Release(self,sender=None):
        self.check(sender)
        self.owner=None
        self.stop()
    def lost(self,n,old,new):
        if self.owner==n and not new:
            self.owner=None
            self.stop()
manager=Manager(bus,'/net/reactivated/Fprint/Manager')
sensor=Sensor(bus,path)
bus.add_signal_receiver(sensor.lost,signal_name='NameOwnerChanged',dbus_interface='org.freedesktop.DBus',bus_name='org.freedesktop.DBus')
service=svc.BusName(name,bus=bus,do_not_queue=True)
GLib.MainLoop().run()
