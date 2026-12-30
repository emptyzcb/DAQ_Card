"""Run the V2 host-only tests with GCC. No programmer or board needed."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = {
    'iocf_lifecycle': ('firmware_stubs', 'Services/Src/io_logic_protocol.c'),
    'eth_task': ('firmware_stubs', 'Services/Src/modbus_tcp.c'),
    'wifi_link': ('wifi_stubs', 'Services/Src/wifi_link.c'),
    'cellular': ('', 'Services/Src/cellular.c Services/Src/cell_wire.c '
                 'Services/Src/cell_settings.c Services/Src/cell_payload.c'),
    'analog_current_breath': ('analog_stubs', 'BSP/Src/bsp_analog_output.c'),
    'io_logic_inputs': ('io_logic_stubs', 'Services/Src/io_logic_engine.c'),
    'modbus_register_map_rs485': ('register_map_stubs', 'Services/Src/modbus_register_map.c '
                                   'Services/Src/modbus_rtu.c Services/Src/modbus_tcp.c'),
    'modbus_tcp': ('stubs', 'Services/Src/modbus_tcp.c'),
    'modbus_master_config': ('stubs', 'Services/Src/modbus_master.c Services/Src/rs485_store.c'),
    'datahub_rs485': ('', 'Services/Src/datahub.c'),
    'network_record': ('', ''),
    'network_mirror': ('', ''),
    'udp_reply_scheduler': ('', ''),
    'v2_bsp': ('v2_stubs', 'BSP/Src/bsp_motion.c BSP/Src/bsp_current_input.c '
               'BSP/Src/bsp_digital_io.c BSP/Src/bsp_pulse_counter.c BSP/Src/bsp_encoder_input.c '
               'Services/Src/digital_io_service.c Core/Src/gpio.c'),
}


def main():
    with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
        for name, (stub, sources) in CASES.items():
            exe = Path(tmp) / (name + '.exe')
            includes = ['tests/host/' + stub] if stub else []
            if name == 'v2_bsp':
                includes += ['Core/Inc', 'Services/Inc', 'BSP/Inc', 'tests/host/stubs']
            else:
                includes += ['Services/Inc', 'tests/host/stubs', 'BSP/Inc', 'Application/Inc']
            command = [os.environ.get('CC', 'gcc'), '-std=c11', '-Wall', '-Wextra']
            if name == 'eth_task':
                # Flash paths are compiled but unreachable in the network task fixture.
                command += ['-Wno-pointer-to-int-cast', '-Wno-int-to-pointer-cast']
            if name == 'cellular':
                # Exercise the optional code separately from the default image.
                command.append('-DBOARD_V2_ENABLE_CELLULAR=1')
            command += ['-I' + path for path in includes]
            command += ['tests/host/test_' + name + '.c', *sources.split(), '-o', str(exe.relative_to(ROOT))]
            subprocess.run(command, cwd=ROOT, check=True, timeout=90)
            subprocess.run([str(exe)], cwd=ROOT, check=True, timeout=20)
            print('PASS', name, flush=True)
        # Include the real socket-driver fixture in the standard V2 suite.
        exe = Path(tmp) / 'w5500.exe'
        subprocess.run([os.environ.get('CC', 'gcc'), '-std=c11', '-Wall', '-Wextra',
                        '-Itests/w5500', '-IBSP/Inc', 'tests/w5500/test_socket.c',
                        'BSP/Src/bsp_w5500.c', '-o', str(exe.relative_to(ROOT))],
                       cwd=ROOT, check=True, timeout=90)
        subprocess.run([str(exe)], cwd=ROOT, check=True, timeout=20)
        print('PASS w5500', flush=True)


if __name__ == '__main__':
    main()
