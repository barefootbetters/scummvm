MODULE := engines/detectivebarbie

MODULE_OBJS = \
	actors.o \
	barbie.o \
	console.o \
	detectivebarbie.o \
	formats.o \
	lines.o \
	metaengine.o \
	names.o \
	pointer.o \
	room.o \
	script.o \
	sound.o \
	state.o \
	text.o \
	rooms/ballroom.o \
	rooms/beach.o \
	rooms/boathouse.o \
	rooms/facade.o \
	rooms/landing.o \
	rooms/library.o \
	rooms/lobby.o \
	rooms/maze.o \
	rooms/people.o \
	rooms/things.o \
	screens/computer.o \
	screens/screen.o \
	screens/signin.o

# This module can be built as a plugin
ifeq ($(ENABLE_DETECTIVEBARBIE), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

# Include common rules
include $(srcdir)/rules.mk

# Detection objects
DETECT_OBJS += $(MODULE)/detection.o
