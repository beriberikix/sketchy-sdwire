# LCSC / JLCPCB part data (snapshot 2026-12-10)

Stock is JLC assembly stock, taken from the jlcsearch.tscircuit.com mirror of JLC's catalogue.
lcsc.com pages render stock with JavaScript, so they could not be fetched. Re-check every
number in the JLC parts library before ordering. "n/a" means the part is not in JLC's in-stock
snapshot (UNVERIFIED).

Fees: JLC Economic PCBA charges $3.07 per unique Extended part and nothing for Basic or "Preferred"
Extended parts. Standard PCBA charges $1.53 per unique part. Source: jlcpcb.com/help/article/pcb-assembly-price, updated 2026-10-22.

| Part | LCSC | Class | JLC stock | $@10 | $@100 | Package |
|---|---|---|---|---|---|---|
| RP2040 | C2040 | Ext | 71,446 | 0.908 | 0.764 | QFN-56 7x7 |
| RP2350A | C42411118 | Ext | 7,734 | 1.210 | 1.133 | QFN-60 7x7 |
| RP2350B | C42415655 | Ext | 6,617 | 1.200 | 1.136 | QFN-80 |
| RP2354A (RP2350A + 2 MB flash in package) | C41378174 | Ext (Global Sourcing) | 5,671 | 1.254 | 1.213 | QFN-60 |
| W25Q16JVUXIQ | C2843335 | Ext | n/a | 1.355 | 1.033 | USON-8 |
| W25Q128JVSIQ | C97521 | Basic | n/a | 2.236 | 1.780 | SOIC-8 |
| 12 MHz crystal X322512MSB4SI | C9002 | Basic | n/a | 0.096 | 0.067 | 3225 |
| XC6206P332MR-G LDO | C5446 | Basic | 742k | 0.144 | 0.105 | SOT-23 |
| SN74CB3Q3257PWR | C397142 | Ext | 1,337 | 0.375 | 0.277 | TSSOP-16 |
| SN74CBTLV3257PWR | C7637 | Ext | 1,203 | 0.393 | 0.285 | TSSOP-16 |
| TS3A27518EPWR | C443721 | Ext | 2,181 | 0.87-1.03 | 0.67-0.85 | TSSOP-24 |
| TS3A27518ERTWR | C2651937 | Ext | 10,935 | 1.24 | 0.93 | WQFN-24 |
| SY6280AAC load switch | C55136 | Ext | 132k | 0.093 | 0.074 | SOT-23-5 |
| TPS22918DBVR | C131941 | Ext | 37k | 0.351 | 0.265 | SOT-23-6 |
| TF-01A microSD socket | C91145 | Ext | 90,938 | 0.194 | 0.154 | SMD |
| HYCW498-USBC16-735B USB-C | C42400252 | Ext | 13,269 | 0.053 | 0.042 | SMD |
| SRV05-4 TVS | C7420376 | Ext, Preferred (no fee) | 508k | 0.085 | 0.075 | SOT-23-6 |
| USBLC6-2P6 | C2827693 | Ext | 61k | 0.156 | 0.122 | SOT-666 |
| GL823K-HCY04 card reader | C284879 | Ext | n/a at JLC (LCSC about 89k) | 0.395 | 0.264 | SSOP-16 |
| USB2640-HZH-02 | C510950 | Ext | **0** | 4.70 | 4.54 | QFN-48 |
| USB2642-I/ML | C219247 | Ext | 12 | 8.91 | 7.47 | QFN-48 |
| CH334P hub | C5373042 | Ext | 41k | 0.366 | 0.275 | QFN-16 |
| CH552E | C967938 | Ext | 8k | 0.428 | 0.318 | MSOP-10 |

Not found or UNVERIFIED on LCSC: FT200XD, RTS5129/5170, AU6435, FE2.1, GL823S, TPD4E05U06, Hirose DM3AT.

What the existing designs use:
- Badgerd SDWireC (verified from its KiCad schematic): USB2640 reader+hub, TS3A27518EPW mux, FT200XD USB-I2C for mux select, M24C02 EEPROM, 24 MHz crystal.
- Linux Automation USB-SD-Mux (from the usbsdmux driver source): USB2642 reader; PCA9536 (classic) or TCA6408 (FAST) GPIO expander. The mux IC is UNVERIFIED because no public schematic was found.
