/* hand-edited draft: 0x763E0 (the backup-RAM header check: "M3SEGA" and the game version, then
   re-initialise the saved settings when the stored revision differs) ends in a tail call on both
   paths (0x2F728 / 0x2F7D4), and its callers use the r3 that call leaves: return it. */

undefined4 f_000763E0(void)

{
  undefined4 extraout_r3;

  f_000CDDB0();
  if ((((DAT_001e0110 != 'M') || (DAT_001e0111 != '3')) || (DAT_001e0112._0_1_ != 'S')) ||
     ((((char)DAT_001e0112 != 'E' || (DAT_001e0114 != 'G')) ||
      ((DAT_001e0115 != 'A' || ((DAT_001e0118 & 0xfffffff0) != (DAT_0016a6c0 & 0xfffffff0))))))) {
    f_0002F728();
    return extraout_r3;
  }
  f_0002F728();
  if (DAT_001e0128 != DAT_0016a6d0) {
    f_0001DEF4();
    f_000CC788();
    f_000CC82C();
    f_000CC6E0();
    f_000D2EA8();
    f_000D2E08();
    f_000AC77C();
    f_000AE198();
    DAT_001e0128 = DAT_0016a6d0;
  }
  f_0002F7D4();
  return extraout_r3;
}
