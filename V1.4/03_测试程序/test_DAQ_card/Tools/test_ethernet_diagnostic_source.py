from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class EthernetDiagnosticSourceTests(unittest.TestCase):
    def test_ethernet_diagnostic_is_the_only_active_test_mode(self):
        main_h = (ROOT / "Core/Inc/main.h").read_text(encoding="utf-8")
        main_c = (ROOT / "Core/Src/main.c").read_text(encoding="utf-8")
        freertos_c = (ROOT / "Core/Src/freertos.c").read_text(encoding="utf-8")

        self.assertIn("#define APP_ETHERNET_DIAGNOSTIC_ONLY 1U", main_h)
        self.assertIn("#define APP_IO_LOGIC_VM_ONLY 0U", main_h)
        self.assertIn("#elif APP_ETHERNET_DIAGNOSTIC_ONLY", main_c)
        self.assertIn("ETH_Test_Run();", main_c)
        self.assertNotIn("ETH_Test_Init();", freertos_c)
        self.assertNotIn("ETH_Test_Process();", freertos_c)

    def test_w5500_control_byte_matches_datasheet(self):
        header = (ROOT / "BSP/Inc/bsp_w5500.h").read_text(encoding="utf-8")
        source = (ROOT / "BSP/Src/bsp_w5500.c").read_text(encoding="utf-8")

        self.assertIn("#define BSP_W5500_RWB_READ         0x00U", header)
        self.assertIn("#define BSP_W5500_RWB_WRITE        0x01U", header)
        self.assertIn("BSP_W5500_RWB_SHIFT", header)
        self.assertIn("((uint32_t)rwb << BSP_W5500_RWB_SHIFT)", source)
        self.assertIn("((uint32_t)BSP_W5500_RWB_WRITE << BSP_W5500_RWB_SHIFT)", source)

    def test_w5500_socket_block_select_uses_four_block_stride(self):
        header = (ROOT / "BSP/Inc/bsp_w5500.h").read_text(encoding="utf-8")

        self.assertIn("0x01U + ((uint8_t)(n) << 2U)", header)
        self.assertIn("0x02U + ((uint8_t)(n) << 2U)", header)
        self.assertIn("0x03U + ((uint8_t)(n) << 2U)", header)

    def test_phy_link_state_uses_lnk_bit_zero(self):
        header = (ROOT / "BSP/Inc/bsp_w5500.h").read_text(encoding="utf-8")
        source = (ROOT / "BSP/Src/bsp_w5500.c").read_text(encoding="utf-8")

        self.assertIn("#define BSP_W5500_PHYCFGR_LNK 0x01U", header)
        self.assertIn("phy & BSP_W5500_PHYCFGR_LNK", source)

    def test_runtime_logs_are_armcc_safe_ascii(self):
        source = (ROOT / "Application/Src/app_eth_test.c").read_text(encoding="utf-8")
        quoted_text = "\n".join(
            line for line in source.splitlines() if 'printf("' in line
        )

        self.assertTrue(quoted_text.isascii())

    def test_socket_commands_wait_for_real_completion(self):
        source = (ROOT / "BSP/Src/bsp_w5500.c").read_text(encoding="utf-8")

        self.assertIn("bsp_w5500_wait_status", source)
        self.assertIn("BSP_W5500_SOCK_INIT", source)
        self.assertIn("BSP_W5500_SOCK_LISTEN", source)
        self.assertIn("irq & BSP_W5500_IR_SEND_OK", source)
        self.assertIn("irq & BSP_W5500_IR_TIMEOUT", source)

    def test_socket_register_constants_match_datasheet(self):
        header = (ROOT / "BSP/Inc/bsp_w5500.h").read_text(encoding="utf-8")

        self.assertIn("#define BSP_W5500_SN_DHAR          0x0006U", header)
        self.assertIn("#define BSP_W5500_IR_CON          0x01U", header)
        self.assertIn("#define BSP_W5500_IR_DISCON       0x02U", header)
        self.assertIn("#define BSP_W5500_IR_RECV         0x04U", header)
        self.assertIn("#define BSP_W5500_IR_TIMEOUT      0x08U", header)
        self.assertIn("#define BSP_W5500_IR_SEND_OK      0x10U", header)

    def test_dynamic_16bit_socket_registers_use_stable_read(self):
        source = (ROOT / "BSP/Src/bsp_w5500.c").read_text(encoding="utf-8")

        self.assertIn("bsp_w5500_sn_read16_stable", source)
        self.assertIn(
            "bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_RX_RSR)", source
        )
        self.assertIn(
            "bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_TX_FSR)", source
        )


if __name__ == "__main__":
    unittest.main()
