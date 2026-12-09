ifeq (1, 0)
# tinyusb
# https://github.com/hathach/tinyusb.git
#
TINYUSBDIR=$(PRJROOT)/lib/hftrx_tinyusb
SRCDIRS += $(TINYUSBDIR)/src
DINCDIR += $(TINYUSBDIR)/src
endif
