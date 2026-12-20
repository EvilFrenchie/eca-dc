/* hand fix: Ghidra typed this void; it returns 0x8FDD0's float result in f1
   (a random value from 0xC3C10 shaped by 0x8FDD0). */
double f_0008FE38(void)

{
  uint uVar1;
  double dVar2;
  
  uVar1 = f_000C3C10();
  dVar2 = f_0008FDD0(uVar1);
  return dVar2;
}
