from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def read(relative_path: str) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


def main() -> None:
    main_h = read("Core/Inc/main.h")
    main_c = read("Core/Src/main.c")
    can_test = read("BSP/Src/bsp_can_test.c")
    project = read("MDK-ARM/F430VI.uvprojx")

    assert "#define APP_CAN_DIAGNOSTIC_ONLY" in main_h
    assert "#define APP_ANALOG_OUTPUT_DIAGNOSTIC_ONLY" in main_h
    assert "BSP_CAN_Diagnostic_Run();" in main_c
    assert "CAN_TEST_TX_STANDARD_ID" in can_test
    assert "0x123U" in can_test
    assert "FDCAN_MODE_INTERNAL_LOOPBACK" not in can_test
    assert "standalone physical-bus test" in can_test
    assert "mode: NORMAL" in can_test
    assert "TX_ACK" in can_test
    assert "TX_DONE" not in can_test
    assert "CAN_TEST_REQUEST_STANDARD_ID" in can_test
    assert "0x321U" in can_test
    assert "CAN_TEST_RESPONSE_STANDARD_ID" in can_test
    assert "0x322U" in can_test
    assert "REQUEST=" in can_test
    assert "RESPONSE_OK=" in can_test
    assert "RESPONSE_FAIL=" in can_test
    assert "can_test_send_response" in can_test
    assert "MX_FDCAN1_Init();" in main_c
    assert "bsp_can_test.c" in project
    assert "bsp_can_test.h" in project

    print("CAN diagnostic source contract: PASS")


if __name__ == "__main__":
    main()
