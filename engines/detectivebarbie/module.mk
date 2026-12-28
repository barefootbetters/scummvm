MODULE := engines/detectivebarbie

MODULE_OBJS = \
	actors.o \
	barbie.o \
	console.o \
	detectivebarbie.o \
	formats.o \
	metaengine.o \
	pointer.o \
	room.o \
	script.o \
	sound.o \
	rooms/landing.o \
	rooms/library.o \
	rooms/lobby.o

# This module can be built as a plugin
ifeq ($(ENABLE_DETECTIVEBARBIE), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

# Include common rules
include $(srcdir)/rules.mk

# Detection objects
DETECT_OBJS += $(MODULE)/detection.o
