/* API is supplied by the fixed io_logic_library.c file. */

// Called every 10 ms by the MCU IO logic task.
void IO_Logic_Run(void)
{
    // INPUT_1 active and INPUT_2 inactive: energize RELAY_1.
    if (IO_INPUT_ACTIVE(INPUT_1) && !IO_INPUT_ACTIVE(INPUT_2))
    {
        IO_OUTPUT_SET(RELAY_1);
    }
    else
    {
        IO_OUTPUT_RESET(RELAY_1);
    }

    // A rising edge on INPUT_3 generates a 1000 ms pulse on TRANSISTOR_1.
    if (IO_INPUT_RISING_EDGE(INPUT_3))
    {
        IO_OUTPUT_PULSE(TRANSISTOR_1, 1000);
    }
}