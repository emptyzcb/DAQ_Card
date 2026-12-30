from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def read(relative_path: str) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


def main() -> None:
    main_h = read("Core/Inc/main.h")
    main_c = read("Core/Src/main.c")
    source = read("BSP/Src/bsp_digital_input_test.c")
    project = read("MDK-ARM/F430VI.uvprojx")

    assert "#define APP_DIGITAL_INPUT_DIAGNOSTIC_ONLY" in main_h
    assert "#define APP_CAN_DIAGNOSTIC_ONLY" in main_h
    assert "BSP_DIGITAL_INPUT_Diagnostic_Run();" in main_c
    assert "DIGITAL_INPUT_TEST_DEBOUNCE_MS" in source
    assert "DIGITAL_INPUT_TEST_REPORT_MS" in source
    assert "1000U" in source
    assert '"%u%u%u%u %u%u%u%u\\r\\n"' in source
    assert "[DI]" not in source
    assert "GPIO_PIN_SET" in source
    assert "GPIO_PIN_RESET" not in source
    assert '"IN1", "PA15"' in source
    assert '"IN2", "PD10"' in source
    assert '"IN3", "PB7"' in source
    assert '"IN4", "PE9"' in source
    assert '"IN5", "PE8"' in source
    assert '"IN6", "PB1"' in source
    assert '"IN7", "PB0"' in source
    assert '"IN8", "PC0"' in source
    assert "bsp_digital_input_test.c" in project
    assert "bsp_digital_input_test.h" in project

    print("Digital input diagnostic source contract: PASS")


if __name__ == "__main__":
    main()
