include ../test_defines.mk

COMMON_DIR = ../common
COMMON_SOURCES = $(wildcard $(COMMON_DIR)/*.c)

TARGET = run_test
TARGET_MODULE = $(OBJDIR)/mod-syslogng__test_syslog_ng.so
SOURCES += $(wildcard ./*.c) $(COMMON_SOURCES))
OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))

WRAP_FUNC=-Wl,--wrap=
MOCK_WRAP= 

LDFLAGS += -g $(addprefix $(WRAP_FUNC),$(MOCK_WRAP))

include ../test_targets.mk
