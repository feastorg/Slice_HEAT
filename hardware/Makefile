# KiBot targets for a BREAD board. Copy to hardware/Makefile and set PRJ_*.
#
# CAUTION: KiBot's -s/--skip-pre SKIPS the named preflight. So the ERC target
# must skip *drc*, and the DRC target must skip *erc*. The fleet shipped these
# inverted for months: every `erc` target ran DRC and every `drc` target ran ERC.
# Both checks still executed, so nothing was missed -- but every violation was
# reported under the wrong job name, which is exactly what made a broken DRC
# look like a passing one.
#
# -i/--invert-sel with no outputs named means "preflights only, no outputs".

KIBOT?=kibot
DEBUG?=
OUT_DIR=Generated
# The board's name for the JLC files: the GitHub repo in CI, else the folder above hardware/.
BOARD?=$(or $(notdir $(GITHUB_REPOSITORY)),$(notdir $(patsubst %/,%,$(dir $(CURDIR)))))
EXTRA_OPS=--banner -1 --log $(OUT_DIR)/kibot.log -E BOARD=$(BOARD) $(DEBUG)
# The JLC panel's PCB, made by the jlc_panel output, and the options for the KiBot run on it: its own log, and
# no preflights (ERC and DRC are for the board, and the first run did them).
PANEL_PCB=$(OUT_DIR)/Panel/$(BOARD)_panel.kicad_pcb
PANEL_OPS=--banner -1 --log $(OUT_DIR)/kibot_panel.log -E BOARD=$(BOARD) $(DEBUG) -s all
PRJ_SCH=BREAD_Slice.kicad_sch
PRJ_PCB=BREAD_Slice.kicad_pcb

.PHONY: erc drc sch_fab pcb_fab erc_and_fab drc_and_fab

# Run ERC only: skip the DRC preflight.
erc:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) -s drc -i

# Run DRC only: skip the ERC preflight.
drc:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) -s erc -i

sch_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_sch interactive_bom bom_html bom_csv

# pcb_fab also makes the JLC order files in Generated/JLC (docs/jlc-ordering.md): the BOM and the
# hand-assembly list from the board, then the Gerber zip, the CPL and the renders from the JLC panel.
pcb_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_pcb gerbers excellon_drill gerber_drills position \
		board_top_png board_bottom_png \
		jlc_bom hand_assembly jlc_panel
	$(KIBOT) $(PANEL_OPS) -e $(PRJ_SCH) -b $(PANEL_PCB) -d $(OUT_DIR) \
		jlc_zip jlc_cpl jlc_panel_top jlc_panel_bottom

erc_and_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_sch interactive_bom bom_html bom_csv

drc_and_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_pcb gerbers excellon_drill gerber_drills position
