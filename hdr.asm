; SNES LoROM Header for Paciencia SNES (Mario Paint Mouse Edition)
.include "hdr.inc"

.BANK 0 SLOT 0
.ORG 0
.SECTION "EmptyVectors" SEMIFREE
EmptyHandler:
    rti
.ENDS

.EMPTYFILL $00
