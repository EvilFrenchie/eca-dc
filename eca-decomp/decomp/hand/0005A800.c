/* hand-edited draft: 0x5A800 calls its command handlers with the object in r3 and the current
   script entry still in r4 (the draft passed r3 only). */

void f_0005A800(int param_1)

{
  int iVar1;
  int *piVar2;
  
  piVar2 = *(int **)(param_1 + 0x90);
  if (*piVar2 <= *(int *)(param_1 + 0xd8)) {
    do {
      iVar1 = piVar2[1];
      if (iVar1 < 6) {
        iVar1 = (*(code *)(&PTR_f_0005AD14_0016c004)[iVar1])(param_1,piVar2);   /* hand: the entry in r4 */
        if (iVar1 != 0) {
          *(int *)(param_1 + 0x90) = *(int *)(param_1 + 0x90) + 0x10;
        }
      }
      else {
        if ((iVar1 != 6) || (*(int *)(param_1 + 0xd4) < 1)) break;
        f_0005ABA0(param_1);
      }
      piVar2 = *(int **)(param_1 + 0x90);
    } while (*piVar2 <= *(int *)(param_1 + 0xd8));
  }
  *(int *)(param_1 + 0xd8) = *(int *)(param_1 + 0xd8) + 1;
  *(int *)(param_1 + 0xdc) = *(int *)(param_1 + 0xdc) + 1;
  return;
}

