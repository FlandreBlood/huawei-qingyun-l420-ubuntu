#!/usr/bin/python3 -I
import dbus, dbus.service as svc, dbus.mainloop.glib, pwd
from gi.repository import GLib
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
        previous=tuple(self.driver.UpdateStatus(100,timeout=3)[8:10])
        token=self.token=object()
        def finish(rc):
            if self.token is not token or self.owner!=sender:return
            status='verify-unknown-error'
            if rc is None:
                self.stop()
            else:
                self.token=None
                try:
                    state=self.driver.UpdateStatus(100,timeout=3)
                    if rc==0 and state[3]==0 and state[4]==300 and tuple(state[8:10])>previous:
                        status='verify-match'
                    elif rc==-1 or (rc==-2 and self.driver.GetNotifyMesg(100,timeout=2)[0]=='Fingerprint identify failed'):
                        status='verify-no-match'
                except dbus.DBusException:
                    pass
            print(status,flush=True)
            self.VerifyStatus(status,True)
        self.driver.Verify(100,1000,0,timeout=35,reply_handler=finish,error_handler=lambda err:finish(None))
    def stop(self):
        if self.token:
            self.token=None
            self.driver.StopOps(100,3,timeout=5,reply_handler=lambda *args:None,error_handler=lambda err:None)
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
