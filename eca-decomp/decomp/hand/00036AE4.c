/* hand-edited draft: 0x36AE4 passes the script entry in r3 to a case-2 callee (the draft called it
   with no argument), and the error print 0xA4B88 gets the registers as the calls before left them
   (extraout_: current values; the draft used the values at entry, in_). */

void f_00036AE4(undefined4 *param_1)

{
  bool bVar1;
  undefined4 extraout_r4;
  undefined4 extraout_r5;
  undefined4 extraout_r6;
  undefined4 extraout_r7;
  undefined4 *extraout_r8;
  int iVar2;
  int *piVar3;
  int iVar4;
  double dVar5;
  double extraout_f1;
  double extraout_f2;
  double extraout_f3;
  double extraout_f4;
  double extraout_f5;
  double extraout_f6;
  double extraout_f7;
  double extraout_f8;
  
  if ((int)param_1[0x48] <= (int)param_1[0x47]) {
    param_1[0x48] = 0;
    bVar1 = false;
LAB_00036b40:
    do {
      piVar3 = (int *)param_1[0x46];
      iVar2 = param_1[0x47];
      if (iVar2 < *piVar3) break;
      dVar5 = (double)DAT_00109940;
      iVar4 = 0;
      if ((uint)piVar3[1] < 5) {
                    /* WARNING: Switch is manually overridden */
        switch(piVar3[1]) {
        case 0:
          iVar4 = *(int *)(param_1[0x46] + 8);
          dVar5 = (double)*(float *)(param_1[0x46] + 0xc);
          break;
        case 1:
          iVar4 = (int)*(float *)(param_1[0x46] + 0xc);
          dVar5 = (double)**(float **)(param_1[0x46] + 8);
          break;
        case 2:
          iVar4 = (int)*(float *)(param_1[0x46] + 0xc);
          (**(code **)(param_1[0x46] + 8))(param_1[0x46]);   /* hand: the entry in r3, the result in f1 */
          dVar5 = extraout_f1;
          break;
        case 3:
          f_00037168(param_1,*(undefined4 *)(param_1[0x46] + 8));
          goto LAB_00036b40;
        case 4:
          iVar4 = f_0016BA40(dVar5,param_1);
          if (iVar4 == 0) {
            bVar1 = true;
            goto LAB_00036c54;
          }
          f_000371CC(param_1);
          goto LAB_00036b40;
        }
      }
      (*(code *)(&PTR_f_00037214_0016b990)[iVar4])(dVar5,param_1);
      iVar2 = param_1[0x48];
      param_1[0x46] = param_1[0x46] + 0x10;
    } while (iVar2 <= (int)param_1[0x47]);
LAB_00036c54:
    f_00036D84(param_1);
    f_00037098(param_1);
    if (bVar1) {
      f_000A4B88(*param_1,extraout_r4,extraout_r5,extraout_r6,extraout_r7,extraout_r8,iVar2,piVar3,extraout_f1,extraout_f2,extraout_f3,
                 extraout_f4,extraout_f5,extraout_f6,extraout_f7,extraout_f8);
    }
  }
  param_1[0x47] = param_1[0x47] + 1;
  return;
}

