/* U1 voltage output: 0–10 V, six seconds per full cycle. */
void IO_Mode_0_Callback(void)
{
    IO_AO_Breath(0, 10000, 6000);
}

void IO_Logic_Main(void)
{
    IO_SetMode(0);
    while (1)
    {
        IO_RunCurrentMode();
        IO_Delay(10);
    }
}
