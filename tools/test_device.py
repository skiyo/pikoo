import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import monitor_control

spec=importlib.util.spec_from_file_location('device',Path(__file__).with_name('device.py'))
device=importlib.util.module_from_spec(spec);spec.loader.exec_module(device)

def entry(label,offset,size,kind=1):
    return struct.pack('<HBBII16sI',0x50aa,kind,0,offset,size,label.encode(),0)

class DeviceSafetyTests(unittest.TestCase):
    def test_usb_receipts(self):
        lines = [tag+'{}' for tag in monitor_control.RECEIPTS]
        with patch.object(device, 'serial_response', return_value=lines+[
                'PIKOO_AGENT_SNAPSHOT private', 'PIKOO_PCM private']), patch('builtins.print') as output:
            device.serial_command('fixture', 'agent state')
            self.assertEqual([c.args[0] for c in output.call_args_list], lines)
        self.assertGreater(monitor_control.wait_seconds('agent ask test'), 75)
        for cmd in ['session trace', 'agent state', 'agent capabilities', 'agent ask hi', 'agent memory {}',
                    'rgb status', 'button check', 'display review', 'body {}', 'touch check']:
            self.assertTrue(monitor_control.supported(cmd))
        for cmd in ['memory status', 'memory list', 'memory list 5', 'memory episodes',
                    'memory search 月亮桥', 'memory forget ep_3', 'memory auto on', 'memory auto off']:
            self.assertTrue(monitor_control.supported(cmd))
        self.assertGreater(monitor_control.wait_seconds('memory episodes'), 5)
        for cmd in ['agent ask hi\nmute','agent export','memory export','memory list\nend','agent ask '+'嗯'*200]:
            self.assertFalse(monitor_control.supported(cmd))

    def test_family_export_handles_partial_reads_and_legacy_rollback(self):
        import sys
        from unittest.mock import Mock
        spec = importlib.util.spec_from_file_location('local_usb',Path(__file__).with_name('local-agent-usb.py'))
        usb = importlib.util.module_from_spec(spec)
        with patch.dict(sys.modules, {'serial': Mock(), 'usb_serial': Mock()}):
            spec.loader.exec_module(usb)
        data = json.dumps(dict(version=2,sequence=1,history=[],memory=[],episodes=[dict(title='月亮桥')],
                               shopping=[],todo=[],calls=[],memory_auto=True),
                          ensure_ascii=False).encode()
        line = usb.SNAPSHOT + data + b'\r\n'
        port = Mock()
        offset = line.index('月'.encode()) + 1
        port.read_until.side_effect = [b'boot\n', line[:7], b'', line[7:offset], line[offset:]]
        raw = usb.wait_for(port, usb.SNAPSHOT)
        self.assertEqual(usb.export_bytes(raw),data)
        legacy = json.loads(usb.export_bytes(raw, True))
        self.assertEqual(legacy, dict(version=2,sequence=1,history=[],memory=[],shopping=[],todo=[],calls=[]))
        with self.assertRaises(SystemExit):
            usb.export_bytes(raw[:-3])

    def test_maintenance_stops_audio_without_ending_the_topic(self):
        state={'topic':'existing-topic','capture':True,'connected':True}
        class Socket:
            def exists(self):return state['connected']
        def command(_socket,value):
            if value=='end':state['topic']=None
            if value=='mute':state['capture']=False
            if value=='close-monitor':state['connected']=False
        with patch.object(device,'registered_socket',return_value=Socket()),patch.object(device,'monitor_command',side_effect=command),patch.object(device.time,'sleep'):
            device.release_monitor('/dev/pikoo-test')
        self.assertEqual(state['topic'],'existing-topic')
        self.assertFalse(state['capture'])
        self.assertFalse(state['connected'])

    def test_monitor_from_another_checkout_is_never_controlled(self):
        with tempfile.TemporaryDirectory() as tmp,patch.dict('os.environ',{'PIKOO_PRIVATE_DIR':tmp}):
            port='/dev/pikoo-test'
            monitor_control.registry_path(port).write_text(json.dumps({'port':port,'project':'/another/project','socket':'/tmp/another.sock'}))
            with self.assertRaisesRegex(RuntimeError,'another project'):monitor_control.registered_socket(port)

    def test_rejects_overlapping_or_out_of_flash_partitions(self):
        for raw in [entry('a',0x9000,0x10000)+entry('b',0x10000,0x20000),entry('a',0xfff000,0x2000)]:
            with self.assertRaises(ValueError):device.partitions(raw)

    def test_rejects_image_crossing_into_credentials_and_path_escape(self):
        with tempfile.TemporaryDirectory() as tmp:
            b=Path(tmp);(b/'partition_table').mkdir()
            (b/'partition_table/partition-table.bin').write_bytes(entry('nvs',0x9000,0x10000)+entry('factory',0x20000,6*1024*1024,0))
            (b/'project_description.json').write_text(json.dumps({'target':'esp32s3','project_name':'pikoo'}))
            (b/'pikoo-board.json').write_text(json.dumps({'board':'waveshare-dualeye-1.28','flash_bytes':device.FLASH_SIZE,'layout':1,'extensions':['audio','wake','display']}))
            (b/'partition.bin').write_bytes(bytes(8192))
            (b/'flasher_args.json').write_text(json.dumps({'flash_files':{'0x8000':'partition.bin'}}))
            with self.assertRaisesRegex(ValueError,'private NVS'):device.build_files(b)
            (b/'flasher_args.json').write_text(json.dumps({'flash_files':{'0x20000':'../escape.bin'}}))
            with self.assertRaises(ValueError):device.build_files(b)

    def test_configuration_only_does_not_require_build_or_overwrite_nvs(self):
        with tempfile.TemporaryDirectory() as tmp:
            config=Path(tmp)/'device.json'
            config.write_text((Path(__file__).resolve().parents[1]/'examples/device.example.json').read_text())
            with patch('sys.argv',['device.py','configure','--port','/dev/fake','--config',str(config)]),patch.object(device,'release_monitor'),patch.object(device,'build_files',side_effect=AssertionError('must not inspect build')),patch.object(device.subprocess,'run') as run:
                device.main()
            commands=[c.args[0] for c in run.call_args_list]
            self.assertEqual(len(commands),2)
            self.assertIn('provision',commands[0]);self.assertIn('reboot',commands[1])
            self.assertNotIn('write_flash',str(commands));self.assertNotIn('YOUR_LIVE_KEY',str(commands))

if __name__=='__main__':unittest.main()
