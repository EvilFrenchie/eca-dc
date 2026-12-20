/* hand-edited draft: 0xAAA98 ends with the tail call 0xAAA08, and its callers read the r3 that call leaves: return it. */

undefined4 f_000AAA98(void)

{
  undefined4 extraout_r3;
  int iVar1;
  undefined4 uVar2;
  undefined4 uVar3;
  undefined4 uVar4;
  
  f_0009CE04(0xa01400,2);
  iVar1 = f_000DC73C();
  uVar3 = *(undefined4 *)(iVar1 + 0x10);
  iVar1 = f_000DC73C();
  uVar4 = *(undefined4 *)(*(int *)(iVar1 + 0x10) + 0x14);
  uVar2 = f_000DC73C();
  uVar2 = f_000DC748(0x48,0,uVar3,uVar4,uVar2);
  f_000AAA08(uVar2);
  return extraout_r3;
}

