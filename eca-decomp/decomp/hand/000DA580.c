/* hand-edited draft: 0xDA580 (split a free block for an allocation) returns the block's user pointer
   (header + 12) in r3; the draft was void, so the allocator got a stale r3 and the heap broke. */

int * f_000DA580(int *param_1,int param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  iVar3 = param_1[2];
  iVar2 = -*param_1 - param_2;
  *param_1 = -*param_1;
  iVar1 = param_1[1];
  if (iVar2 < 5) {
    (&DAT_003b3534)[iVar1] = param_1[2];
    (&DAT_003b3530)[iVar3] = param_1[1];
    DAT_003b34e0 = DAT_003b34e0 + -1;
    param_1[*param_1 + -1] = *param_1;
  }
  else {
    param_1[param_2] = -iVar2;
    param_1[param_2 + 1] = param_1[1];
    param_1[param_2 + 2] = param_1[2];
    param_1[param_2 + iVar2 + -1] = param_1[param_2];
    (&DAT_003b3534)[iVar1] = (&DAT_003b3534)[iVar1] + param_2;
    (&DAT_003b3530)[iVar3] = (&DAT_003b3530)[iVar3] + param_2;
    *param_1 = param_2;
    param_1[param_2 + -1] = param_2;
  }
  param_1[1] = (int)(param_1 + 3);
  param_1[2] = (int)(param_1 + 3);
  DAT_003b34e8 = DAT_003b34e8 - *param_1;
  return param_1 + 3;   /* hand: the block's user pointer, in r3 */
}

