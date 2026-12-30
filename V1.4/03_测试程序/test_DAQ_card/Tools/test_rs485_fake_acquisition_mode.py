from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class Rs485FakeAcquisitionModeTests(unittest.TestCase):
    def test_standalone_rs485_modbus_mode_remains_available(self):
        main_h = (ROOT / "Core/Inc/main.h").read_text(encoding="utf-8")

        self.assertIn("#define APP_CAN_DIAGNOSTIC_ONLY 0U", main_h)
        self.assertIn("#define APP_RS485_MINIMAL_MODBUS_ONLY 0U", main_h)
        self.assertIn("#define APP_ETHERNET_DIAGNOSTIC_ONLY 1U", main_h)
        self.assertIn("#define MODBUS_REGISTER_TEST_MODE 1U", main_h)

    def test_fake_registers_cover_all_upper_computer_poll_ranges(self):
        register_map = (
            ROOT / "Services/Src/modbus_register_map.c"
        ).read_text(encoding="utf-8")

        self.assertIn("HAL_GetTick() / 100U", register_map)
        self.assertIn("address >= 0x0010U", register_map)
        self.assertIn("address < 0x0018U", register_map)
        self.assertIn("address >= 0x0020U", register_map)
        self.assertIn("address < 0x0026U", register_map)
        self.assertIn("address >= 0x0030U", register_map)
        self.assertIn("address < 0x0033U", register_map)

    def test_link_stats_registers_expose_rs485_counters(self):
        register_map = (
            ROOT / "Services/Src/modbus_register_map.c"
        ).read_text(encoding="utf-8")

        self.assertIn('address >= 0x0040U', register_map)
        self.assertIn('address < 0x0044U', register_map)
        self.assertIn("RS485_UART_GetStats(&stats)", register_map)
        self.assertIn("stats.rx_frames", register_map)
        self.assertIn("stats.bad_frames", register_map)
        self.assertIn("stats.dropped", register_map)
        self.assertIn("stats.tx_frames", register_map)

    def test_minimal_runner_starts_only_modbus_business_task(self):
        main_c = (ROOT / "Core/Src/main.c").read_text(encoding="utf-8")
        start = main_c.index("static void RS485_MinimalModbus_Test_Run(void)")
        end = main_c.index("/* USER CODE BEGIN PFP */", start)
        minimal_runner = main_c[start:end]

        self.assertIn("RS485_UART_Init();", minimal_runner)
        self.assertIn("xTaskCreate(Task_modbus_rtu", minimal_runner)
        self.assertNotIn("xTaskCreate(Task_io_logic", minimal_runner)
        self.assertNotIn("xTaskCreate(Task_ad7606", minimal_runner)


if __name__ == "__main__":
    unittest.main()
