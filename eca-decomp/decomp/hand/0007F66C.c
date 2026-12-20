/* hand-edited draft: 0x7F66C marks empty slots of its float array with the integer -1 (li r31,-1;
   stw) and finds them with cmpwi -1; Ghidra, typing the array float, wrote the pattern 0xFFFFFFFF as
   -NAN. The marks are integers. */

void f_0007F66C(void)

{
  int iVar1;
  float fVar2;
  float *pfVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  int iVar7;
  float *pfVar8;
  float afStack_28 [7];
  
  iVar1 = DAT_002ad144;
  iVar5 = 0;
  if (0 < DAT_002ad144) {
    iVar4 = 0;
    pfVar3 = afStack_28;
    do {
      afStack_28[*(int *)((int)&DAT_002ad148 + iVar4)] = DAT_00133c00;
      iVar5 = iVar5 + 1;
      pfVar3 = pfVar3 + 1;
      *(int *)pfVar3 = -1;
      iVar4 = iVar4 + 4;
    } while (iVar5 < DAT_002ad144);
  }
  iVar5 = 0;
  if (0 < DAT_002ad144) {
    pfVar3 = (float *)&DAT_002ad148;
    do {
      iVar4 = 0;
      iVar6 = 0;
      if (0 < DAT_002ad144) {
        iVar7 = 0;
        do {
          if (afStack_28[*(int *)((int)&DAT_002ad148 + iVar7)] < afStack_28[(int)*pfVar3]) {
            iVar4 = iVar4 + 1;
          }
          iVar6 = iVar6 + 1;
          iVar7 = iVar7 + 4;
        } while (iVar6 < DAT_002ad144);
      }
      if (iVar4 < DAT_002ad144 + -1) {
        pfVar8 = afStack_28 + iVar4;
        do {
          if (*(int *)(pfVar8 + 1) == -1) break;
          iVar4 = iVar4 + 1;
          pfVar8 = pfVar8 + 1;
        } while (iVar4 < DAT_002ad144 + -1);
      }
      iVar5 = iVar5 + 1;
      fVar2 = *pfVar3;
      pfVar3 = pfVar3 + 1;
      afStack_28[iVar4 + 1] = fVar2;
    } while (iVar5 < DAT_002ad144);
  }
  iVar5 = 0;
  if (0 < DAT_002ad144) {
    pfVar3 = afStack_28;
    iVar4 = 0;
    do {
      pfVar3 = pfVar3 + 1;
      iVar5 = iVar5 + 1;
      *(float *)((int)&DAT_002ad148 + iVar4) = *pfVar3;
      iVar4 = iVar4 + 4;
    } while (iVar5 < iVar1);
  }
  return;
}

