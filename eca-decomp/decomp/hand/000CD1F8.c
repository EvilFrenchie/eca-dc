/* hand-edited draft: 0xCD1F8 stores whole words to hardware registers it also reads byte by byte
   (0xFE0DE140, stwbrx: Ghidra's expression is already byte-swapped); the stores are
   written through the address, so each access keeps its own width. */

void f_000CD1F8(int param_1,int param_2,int param_3)

{
  uint uVar1;
  byte bVar2;
  byte bVar3;
  byte bVar4;
  undefined1 uVar5;
  byte bVar6;
  uint uVar7;
  
  if (DAT_001e0108 != '\x01') {
    if (param_2 == 0) {
      if (param_3 == 0) {
        uVar7 = (uint)DAT_001e011f;
      }
      else {
        uVar7 = (uint)DAT_001e0120;
      }
    }
    else if (param_3 == 0) {
      uVar7 = (uint)DAT_001e0121;
    }
    else {
      uVar7 = (uint)DAT_001e0122;
    }
    if ((DAT_001e0104 == '\x01') && (param_1 != 1)) {
      uVar5 = DAT_fe0de143;
      uVar5 = DAT_fe0de142;
      bVar3 = DAT_fe0de141;
      bVar2 = DAT_fe0de140;
      if (false) {
        bVar2 = bVar3;
      }
      bVar6 = DAT_fe0de143;
      bVar3 = DAT_fe0de142;
      bVar4 = DAT_fe0de141;
      uVar1 = (uint)bVar6 << 0x18 | (uint)bVar3 << 0x10;
      bVar3 = DAT_fe0de140;
      if (true) {
        uVar7 = bVar2 - uVar7 & 0xff | uVar1 | (uint)bVar4 << 8;
      }
      else {
        uVar7 = (bVar2 - uVar7) * 0x100 & 0xff00 | uVar1 | bVar3;
      }
      *(uint *)0xfe0de140 = uVar7 << 0x18 | (uVar7 & 0xff00) << 8 | uVar7 >> 8 & 0xff00 | uVar7 >> 0x18;
    }
    else {
      uVar5 = DAT_fe0de143;
      uVar5 = DAT_fe0de142;
      bVar3 = DAT_fe0de141;
      bVar2 = DAT_fe0de140;
      if (true) {
        bVar2 = bVar3;
      }
      bVar6 = DAT_fe0de143;
      bVar3 = DAT_fe0de142;
      bVar4 = DAT_fe0de141;
      uVar1 = (uint)bVar6 << 0x18 | (uint)bVar3 << 0x10;
      bVar3 = DAT_fe0de140;
      if (false) {
        uVar7 = bVar2 - uVar7 & 0xff | uVar1 | (uint)bVar4 << 8;
      }
      else {
        uVar7 = (bVar2 - uVar7) * 0x100 & 0xff00 | uVar1 | bVar3;
      }
      *(uint *)0xfe0de140 = uVar7 << 0x18 | (uVar7 & 0xff00) << 8 | uVar7 >> 8 & 0xff00 | uVar7 >> 0x18;
    }
  }
  return;
}

