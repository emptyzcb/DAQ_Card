from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def main() -> None:
    source = (ROOT / "BSP/Src/bsp_digital_io.c").read_text(encoding="utf-8")

    expected_order = [
        "BOARD_SWITCH_X4_GPIO_Port",  # IN1: board leftmost terminal
        "BOARD_SWITCH_X3_GPIO_Port",  # IN2
        "BOARD_SWITCH_X2_GPIO_Port",  # IN3
        "BOARD_SWITCH_X1_GPIO_Port",  # IN4
        "BOARD_SWITCH_X8_GPIO_Port",  # IN5
        "BOARD_SWITCH_X7_GPIO_Port",  # IN6
        "BOARD_SWITCH_X6_GPIO_Port",  # IN7
        "BOARD_SWITCH_X5_GPIO_Port",  # IN8: board rightmost terminal
    ]

    positions = [source.index(name) for name in expected_order]
    assert positions == sorted(positions), "Digital inputs are not ordered left-to-right"

    print("Digital input physical-order mapping: PASS")


if __name__ == "__main__":
    main()
