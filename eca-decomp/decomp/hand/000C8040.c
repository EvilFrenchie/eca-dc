/* hand-edited draft: 0xC8040 stores whole words to hardware registers it also reads byte by byte
   (0xF118000C, stwbrx: Ghidra's expression is already byte-swapped); the stores are
   written through the address, so each access keeps its own width. */

void f_000C8040(void)

{
  undefined1 auStack_50 [16];
  undefined4 local_40;
  undefined4 local_3c;
  undefined4 local_38;
  undefined4 local_30;
  undefined4 local_2c;
  undefined *local_20;
  
  local_2c = 0;
  local_30 = 1;
  local_3c = 0;
  local_40 = 1;
  f_000C48A4(auStack_50,&local_40,&local_30,DAT_003b2b24 + 0x20,0,0,8,5,&DAT_003b2b40);
  f_000B5508();
  f_000B5508();
  f_000B5508();
  f_000C53B0();
  f_000B5508();
  f_000B5508();
  f_000B5508();
  f_000CD708();
  local_40 = 0x4000000;
  f_000C48A4(auStack_50,&local_40,&DAT_003b2cd4,DAT_003b2b24 + 0x20,0,0,8,5,&DAT_003b2b40);
  local_20 = &DAT_f118000c;
  *(uint *)0xf118000c = 0x3000000;
  f_000D36E0(0xd4347);
  f_000CE448(4,2,0x42);
  f_000CE448(0x10,4,0x80000000);
  f_000D36E0(0xd4347);
  f_000CE448(4,2,0x42);
  f_000CE448(0x10,4,0x80000000);
  f_000CD6D0();
  f_000B5508();
  f_000B5508();
  f_000B5508();
  local_40 = 0;
  f_000C48A4(auStack_50,&local_40,&DAT_003b2cd4,DAT_003b2b24 + 0x19,0,0,10,5,&DAT_003b2f6c);
  local_3c = 0;
  local_38 = 0;
  f_000C48A4(auStack_50,&local_40,&DAT_003b2cd4,DAT_003b2b24 + 0x62,0,0,0xb,5,&DAT_003b2f6c);
  f_000B5508();
  f_000B5508();
  return;
}

