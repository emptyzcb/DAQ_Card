from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class Ad7606DriverContractTests(unittest.TestCase):
    def test_board_pin_map_matches_schematic(self):
        pins = (ROOT / "BSP/Inc/board_pins.h").read_text(encoding="utf-8")
        expected = {
            "BOARD_AD7606_OS0_Pin": "GPIO_PIN_4",
            "BOARD_AD7606_OS1_Pin": "GPIO_PIN_5",
            "BOARD_AD7606_OS2_Pin": "GPIO_PIN_6",
            "BOARD_AD7606_RANGE_Pin": "GPIO_PIN_7",
            "BOARD_AD7606_CONVST_Pin": "GPIO_PIN_8",
            "BOARD_AD7606_RESET_Pin": "GPIO_PIN_9",
            "BOARD_AD7606_SCLK_Pin": "GPIO_PIN_3",
            "BOARD_AD7606_DOUTA_Pin": "GPIO_PIN_5",
            "BOARD_AD7606_DOUTB_Pin": "GPIO_PIN_4",
            "BOARD_AD7606_CS_Pin": "GPIO_PIN_6",
            "BOARD_AD7606_BUSY_Pin": "GPIO_PIN_7",
        }
        for name, pin in expected.items():
            self.assertIn(f"#define {name}", pins)
            self.assertIn(pin, pins[pins.index(name):pins.index(name) + 100])

    def test_driver_uses_dual_serial_outputs(self):
        header = (ROOT / "BSP/Inc/bsp_ad7606.h").read_text(encoding="utf-8")
        source = (ROOT / "BSP/Src/bsp_ad7606.c").read_text(encoding="utf-8")
        self.assertNotIn("BSP_AD7606_DATA_MASK", header)
        self.assertIn("BSP_AD7606_DOUTA_Pin", source)
        self.assertIn("BSP_AD7606_DOUTB_Pin", source)
        self.assertIn("BSP_AD7606_RunSelfTest", source)

    def test_serial_reader_captures_on_falling_edge(self):
        source = (ROOT / "BSP/Src/bsp_ad7606.c").read_text(encoding="utf-8")
        start = source.index("static void ad7606_read_serial")
        end = source.index("static void ad7606_finish_sample", start)
        reader = source[start:end]

        clock_low = reader.index(
            "BSP_AD7606_SCLK_Pin, GPIO_PIN_RESET", reader.index("for (bit = 0U")
        )
        sample_a = reader.index("HAL_GPIO_ReadPin(BSP_AD7606_DOUTA_GPIO_Port", clock_low)
        sample_b = reader.index("HAL_GPIO_ReadPin(BSP_AD7606_DOUTB_GPIO_Port", sample_a)
        clock_high = reader.index("BSP_AD7606_SCLK_Pin, GPIO_PIN_SET", sample_b)

        self.assertLess(clock_low, sample_a)
        self.assertLess(sample_a, sample_b)
        self.assertLess(sample_b, clock_high)

    def test_diagnostic_alternates_both_hardware_ranges(self):
        source = (ROOT / "Core/Src/main.c").read_text(encoding="utf-8")
        start = source.index("static void AD7606_Diagnostic_Run(void)")
        end = source.index("#endif", start)
        diagnostic = source[start:end]

        self.assertIn("BSP_AD7606_SetRange(BSP_AD7606_RANGE_10V)", diagnostic)
        self.assertIn("BSP_AD7606_SetRange(BSP_AD7606_RANGE_5V)", diagnostic)
        self.assertIn("BSP_AD7606_RANGE_GPIO_Port", source)
        self.assertIn("selected=+/-10V pin=%u hold=3s", diagnostic)
        self.assertIn("selected=+/-5V pin=%u hold=3s", diagnostic)
        self.assertIn("AD7606_RANGE_HOLD_MS", source)

    def test_service_runs_and_reports_self_test(self):
        header = (ROOT / "Services/Inc/ad7606_service.h").read_text(encoding="utf-8")
        source = (ROOT / "Services/Src/ad7606_service.c").read_text(encoding="utf-8")
        self.assertIn("self_test", header)
        self.assertIn("BSP_AD7606_RunSelfTest", source)

    def test_fake_modbus_mode_does_not_start_real_adc(self):
        main_h = (ROOT / "Core/Inc/main.h").read_text(encoding="utf-8")
        main_c = (ROOT / "Core/Src/main.c").read_text(encoding="utf-8")
        start = main_c.index("static void RS485_MinimalModbus_Test_Run(void)")
        end = main_c.index("/* USER CODE BEGIN PFP */", start)
        minimal_runner = main_c[start:end]

        self.assertIn("#define MODBUS_REGISTER_TEST_MODE 1U", main_h)
        self.assertNotIn("AD7606_SERVICE_Init();", minimal_runner)
        self.assertNotIn("xTaskCreate(Task_ad7606", minimal_runner)
        self.assertNotIn("xTaskCreate(Task_io_logic", minimal_runner)
        self.assertIn("xTaskCreate(Task_modbus_rtu", minimal_runner)

    def test_debug_uart_reports_self_test_and_samples(self):
        source = (ROOT / "Services/Src/ad7606_service.c").read_text(encoding="utf-8")
        self.assertIn("[AD7606] self-test=", source)
        self.assertIn("ad7606_log_sample(\"first\")", source)
        self.assertIn(">= 1000U", source)
        self.assertIn("BUSY_PULLUP=%u", source)
        self.assertIn("BSP_AD7606_ProbeBusyWithPullup", source)
        self.assertIn("ad7606_log_sample(\"recovered\")", source)

    def test_standalone_diagnostic_bypasses_rtos_and_uses_direct_idr(self):
        main_h = (ROOT / "Core/Inc/main.h").read_text(encoding="utf-8")
        main_c = (ROOT / "Core/Src/main.c").read_text(encoding="utf-8")
        bsp_c = (ROOT / "BSP/Src/bsp_ad7606.c").read_text(encoding="utf-8")
        self.assertIn("#define APP_AD7606_DIAGNOSTIC_ONLY", main_h)
        self.assertIn("AD7606_Diagnostic_Run();", main_c)
        self.assertIn("BSP_AD7606_BUSY_GPIO_Port->IDR", bsp_c)
        self.assertIn("DWT->CYCCNT", bsp_c)
        self.assertIn("scan_cycles", bsp_c)
        main_body = main_c[main_c.index("int main(void)"):]
        self.assertIn("APP_AD7606_DIAGNOSTIC_ONLY", main_body)
        declarations = main_c[:main_c.index("int main(void)")]
        self.assertNotIn("  AD7606_Diagnostic_Run();", declarations)


if __name__ == "__main__":
    unittest.main()
