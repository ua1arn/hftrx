ifeq (1, 1)
# custom application - ham radio transciever
SRCDIRS += $(PRJROOT)/lib/app/src
DINCDIR += $(PRJROOT)/lib/app/src
DINCDIR += $(PRJROOT)/lib/app
endif

ifeq (1, 0)
# custom application
SRCDIRS += $(PRJROOT)/lib/xhelpert507
DINCDIR += $(PRJROOT)/lib/xhelpert507
endif
