obj-m := l420_ec.o l420_bl.o l420_edp.o l420_vg0_edp.o

# Additional installer module, built with the matching backlight.
ifeq ($(L420_LID),1)
obj-m += kl26_lid.o
endif
