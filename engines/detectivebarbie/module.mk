MODULE := engines/detectivebarbie

MODULE_OBJS = \
	actors.o \
	barbie.o \
	console.o \
	detectivebarbie.o \
	flat.o \
	formats.o \
	lines.o \
	metaengine.o \
	movie.o \
	names.o \
	photos.o \
	pointer.o \
	room.o \
	script.o \
	sound.o \
	state.o \
	text.o \
	rooms/attic.o \
	rooms/ballroom.o \
	rooms/beach.o \
	rooms/boathouse.o \
	rooms/facade.o \
	rooms/frontdesk.o \
	rooms/gameroom.o \
	rooms/gazebo.o \
	rooms/greenhouse.o \
	rooms/honeymoon.o \
	rooms/kitchen.o \
	rooms/landing.o \
	rooms/launcher.o \
	rooms/library.o \
	rooms/lighthouse.o \
	rooms/lobby.o \
	rooms/maze.o \
	rooms/people.o \
	rooms/study.o \
	rooms/things.o \
	screens/chase.o \
	screens/computer.o \
	screens/glider.o \
	screens/postcards.o \
	screens/race.o \
	screens/scrapbook.o \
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
