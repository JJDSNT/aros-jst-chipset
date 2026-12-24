# Standalone entry point: works from a plain clone. Inside an AROS source tree,
# mmakefile.src builds the same library with AROS's own build system.
.DEFAULT_GOAL := help
.PHONY: help doctor test setup library check-aros demo playback watch farol check-synth listen patch-aros clean

CHECK_AROS = python3 scripts/check-aros.py $(ARGS)

help:
	@echo "make doctor       show what this machine can run and what is missing"
	@echo "make test         build and test the chipset adapter on Linux (start here)"
	@echo
	@echo "With your own hosted linux-x86_64 AROS build:"
	@echo "make setup AROS_BUILD=dir                select it, once"
	@echo "make setup AROS_CC=gcc AROS_SDK=dir      or select compiler and AROS/Developer"
	@echo "make library      build chipset.library, m68kemu.library and ChipsetRun"
	@echo "make check-aros   library, plus tests inside AROS"
	@echo "make demo         check-aros, plus JST loading State of the Art (TEST mode)"
	@echo "make playback     attempt the full demo without a display, for a limited time"
	@echo "make check-synth  a 68k program's MIDI through MIDIHub Synth, beside Paula; recorded and checked"
	@echo "make listen       the same in a window and on your own sound output"
	@echo "make farol        the native demo Farol, in a window and with sound"
	@echo "make watch        run the full demo on your display until you close its window"
	@echo
	@echo "In an AROS source tree:"
	@echo "make patch-aros AROS_SOURCE=dir          add the provider to its rom/m68kemu"
	@echo
	@echo "make clean        remove builds; keep downloads and test logs"
	@echo "ARGS= passes extra options (test: to CMake; others: to the script)"

doctor:
	@sh scripts/doctor.sh

test:
	sh scripts/check.sh $(ARGS)

setup:
	@AROS_BUILD="$(AROS_BUILD)" AROS_CC="$(AROS_CC)" AROS_SDK="$(AROS_SDK)" sh scripts/setup-pair.sh

library:
	$(CHECK_AROS) --m68kemu --build-only

check-aros:
	$(CHECK_AROS) --m68kemu

demo:
	$(CHECK_AROS) --state-of-the-art

playback:
	$(CHECK_AROS) --playback

watch:
	$(CHECK_AROS) --watch

farol:
	FAROL=300 $(CHECK_AROS) --beacon --limit 300

check-synth:
	python3 scripts/check-synth.py $(ARGS)

listen:
	python3 scripts/check-synth.py --listen $(ARGS)

patch-aros:
	@test -n "$(AROS_SOURCE)" || { echo "Usage: make patch-aros AROS_SOURCE=dir" >&2; exit 2; }
	sh scripts/fetch-sources.sh rigel
	python3 scripts/prepare-m68kemu.py --into "$(AROS_SOURCE)"

clean:
	rm -rf .work/host-build .work/native
