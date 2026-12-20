/* hand-edited draft: 0x4E47C ends with the tail call 0x9D00C, and its callers read the r3 that call leaves: return it. */

undefined4 f_0004E47C(void)

{
  undefined4 extraout_r3;
  undefined4 local_38;
  undefined4 local_34;
  undefined4 local_30;
  undefined4 local_28;
  undefined4 local_24;
  undefined4 local_20;
  
  local_38 = DAT_00115e94;
  local_34 = DAT_00115e94;
  local_30 = DAT_00115e94;
  f_0002CDF0(&local_38);
  local_28 = 0;
  local_24 = 0x2000;
  local_20 = 0;
  f_0004D448(DAT_001f01c8,&local_38,&local_28);
  f_00034DE8(DAT_001f01c8,&DAT_00116550);
  *(undefined4 *)(DAT_001f01c8 + 4) = DAT_00115e98;
  f_0009D00C(0xa01605);
  return extraout_r3;
}

