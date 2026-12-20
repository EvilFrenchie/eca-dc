/* hand-edited draft: 0x99328 passes its first three arguments on to 0xCAF50 in r3-r5 and the
   value from 0x98F9C in r6 (the draft passed r6 and r11 as the first two). */

void f_00099328(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  undefined4 uVar1;
  undefined4 uVar2;
  
  uVar1 = f_00098F48(param_4);
  uVar2 = f_00098F9C(param_4);
  f_000CAF50(param_1,param_2,param_3,uVar2);   /* hand: x, y, flags in r3-r5, the value in r6 */
  f_000D35B8(uVar1);
  return;
}

