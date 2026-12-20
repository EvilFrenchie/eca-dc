/* hand-edited draft: 0xBFA00 takes a register pair from 0x7FBE8, which returns *(0x1F0000) in r3 and
   leaves r4 as the caller set it (the draft widened r3 alone, so the high half was 0). */

uint f_000BFA00(undefined4 param_1)

{
  byte bVar1;
  byte bVar2;
  byte bVar3;
  byte bVar4;
  undefined4 uVar5;
  uint uVar6;
  uint uVar7;
  int iVar8;
  undefined4 *puVar9;
  undefined4 *puVar10;
  undefined4 *puVar11;
  
  uVar5 = f_0007FB14(param_1);
  uVar6 = f_0007FBE8();   /* hand: r3 = *(0x1F0000) */
  uVar7 = uVar5;          /* hand: r4, which 0x7FBE8 leaves as passed */
  puVar9 = (undefined4 *)(((uVar7 & 0x3f7fffff) << 2 | uVar7 >> 0x1e) + DAT_001e0214);
  bVar1 = *(byte *)((int)puVar9 + 0x23);
  bVar2 = *(byte *)((int)puVar9 + 0x22);
  bVar3 = *(byte *)((int)puVar9 + 0x21);
  bVar4 = *(byte *)(puVar9 + 8);
  while( true ) {
    iVar8 = ((uVar6 & 0x3f7fffff) << 2 | uVar6 >> 0x1e) + DAT_001e0214;
    puVar9[7] = (uint)*(byte *)(iVar8 + 0x1c) << 0x18 | (uint)*(byte *)(iVar8 + 0x1d) << 0x10 |
                (uint)*(byte *)(iVar8 + 0x1e) << 8 | (uint)*(byte *)((int)puVar9 + 0x1f);
    if ((*(byte *)(iVar8 + 0x23) & 1) != 0) break;
    uVar6 = (uint)*(byte *)(iVar8 + 0x22) << 0x10 | (uint)*(byte *)(iVar8 + 0x21) << 8 |
            (uint)*(byte *)(iVar8 + 0x20);
    puVar9[8] = DAT_001e0220 << 0x18 | (DAT_001e0220 & 0xff00) << 8 | (DAT_001e0220 & 0xff0000) >> 8
                | *(byte *)((int)puVar9 + 0x23) & 0xfe;
    puVar10 = (undefined4 *)
              (((DAT_001e0220 & 0x3e7fffff) << 2 | DAT_001e0220 >> 0x1e) + DAT_001e0214);
    iVar8 = 10;
    puVar11 = puVar10;
    do {
      *puVar11 = *puVar9;
      puVar9 = puVar9 + 1;
      puVar11 = puVar11 + 1;
      iVar8 = iVar8 + -1;
    } while (iVar8 != 0);
    DAT_001e0220 = (DAT_001e0220 & 0xfeffffff) + 10;
    puVar9 = puVar10;
  }
  puVar9[8] = (uint)bVar4 << 0x18 | (uint)bVar3 << 0x10 | (uint)bVar2 << 8 |
              bVar1 & 1 | *(byte *)((int)puVar9 + 0x23) & 0xfe;
  return uVar7;
}

