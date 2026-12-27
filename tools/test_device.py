import base64
import hashlib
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
    def test_older_image_cannot_discard_links(self):
        with tempfile.TemporaryDirectory() as d, patch.object(device, "serial_response") as response:
            image=Path(d)/"firmware.bin"
            image.write_bytes(bytes(0x20000)+b"PIKOO3\n")
            standby=["diag: board=test state=5 muted=1 upload=0"]
            for count in (None, 3, 0):
                state={"ok":True,"schema":4,"photo_links":count}
                response.side_effect=[standby, ["PIKOO_AGENT_MEMORY "+json.dumps(state)]]
                if count == 0:
                    device.guard_older_image("test",image)
                else:
                    with self.assertRaisesRegex(ValueError,"direct downgrade"):
                        device.guard_older_image("test",image)
            response.side_effect=[["diag: board=test state=0 muted=0 upload=0"]]
            with self.assertRaisesRegex(ValueError,"export the current"):
                device.guard_older_image("test",image)
            response.side_effect=[standby, []]
            with self.assertRaisesRegex(ValueError,"Cannot check"):
                device.guard_older_image("test",image)
            response.reset_mock()
            image.write_bytes(bytes(0x20000)+b"PIKOO4\nepisode_photos")
            device.guard_older_image("test",image)
            response.assert_not_called()

    def test_k1_image_binding(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            app = root / 'pikoo.bin'
            app.write_bytes(b'pic:pikoo-k1-live-v2\0')
            extensions = ['camera','display','audio','button','wifi']
            board = root / 'pikoo-board.json'
            lock = root / 'pikoo-dependencies.lock'
            board.write_text('{}')
            lock.write_text('live')
            with self.assertRaises(ValueError):
                device.verify_round_image(root,app,extensions)
            (root/'pikoo.bin.identity').write_text('ON ' + ' '.join(
                hashlib.sha256(p.read_bytes()).hexdigest() for p in (app,board,lock)))
            device.verify_round_image(root,app,extensions)
            with self.assertRaises(ValueError):
                device.verify_round_image(root,app,extensions[1:])
            for p in (app,board,lock):
                original=p.read_bytes()
                p.write_bytes(original+b'other')
                with self.assertRaises(ValueError):
                    device.verify_round_image(root,app,extensions)
                p.write_bytes(original)

    def test_qvga_does_not_masquerade_as_default(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            app,board,lock=(root/name for name in ("pikoo.bin","pikoo-board.json","pikoo-dependencies.lock"))
            app.write_bytes(b'pic:pikoo-k1-qvga-v2\0')
            board.write_text('{}')
            lock.write_text('live')
            extensions=['camera','display','audio','button','wifi']
            digest=' '.join(hashlib.sha256(p.read_bytes()).hexdigest() for p in (app,board,lock))
            identity=root/'pikoo.bin.identity'
            identity.write_text('ON '+digest)
            with self.assertRaises(ValueError):
                device.verify_round_image(root,app,extensions)
            identity.write_text('QVGA '+digest)
            device.verify_round_image(root,app,extensions)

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
        for cmd in ['files inspect', 'files finish 00000001']:
            self.assertTrue(monitor_control.supported(cmd))
            self.assertGreaterEqual(monitor_control.wait_seconds(cmd), 60)
        for cmd in ['files status', 'files list photos 5', 'memory tasks', 'memory tasks 5',
                    'memory check', 'memory check --deep', 'perf status', 'heap status', 'tasks status',
                    'network stats', 'audio stats', 'camera stats', 'storage stats', 'memory episodes 5', 'memory status', 'memory list', 'memory list 5', 'memory episodes',
                    'memory search 月亮桥', 'memory forget ep_3', 'memory auto on', 'memory auto off']:
            self.assertTrue(monitor_control.supported(cmd))
        self.assertTrue(monitor_control.diagnostic('PIKOO_RUNTIME {"session_steps":10}'))
        self.assertGreaterEqual(monitor_control.wait_seconds('memory check --deep'), 60)
        self.assertGreater(monitor_control.wait_seconds('memory episodes'), 5)
        for cmd in ('agent memory {}', 'memory forget ep_3', 'memory auto on', 'memory auto off'):
            self.assertGreater(monitor_control.wait_seconds(cmd), 15)
        for cmd, window in [('touch calibrate', 60), ('touch trace', 30)]:
            self.assertTrue(monitor_control.supported(cmd))
            self.assertGreater(monitor_control.wait_seconds(cmd), window)
        self.assertEqual(monitor_control.wait_seconds('memory status'), 3)
        for cmd in ['agent ask hi\nmute','agent export','memory export','memory list\nend','agent ask '+'嗯'*200]:
            self.assertFalse(monitor_control.supported(cmd))

    def test_blind_video_evidence(self):
        from unittest.mock import Mock
        for cmd in ("video card 224", "video card 320", "video link"):
            self.assertTrue(monitor_control.supported(cmd))
            self.assertGreater(monitor_control.wait_seconds(cmd), 90)
            port = Mock()
            port.read.side_effect = [b"PIKOO_VIDEO result=ok route=loopback\n",
                                     b"PIKOO_VIDEO preflight=video_",b"unconfirmed\n"]
            usb = Mock()
            usb.ConsoleSerial.return_value = port
            with patch.dict("sys.modules",usb_serial=usb), patch.object(device.time,"monotonic",side_effect=[0,2,3,4,5,6]):
                rows=device.serial_response("test",cmd,98)
            self.assertEqual(rows[-1],"PIKOO_VIDEO preflight=video_unconfirmed")
            self.assertTrue(monitor_control.diagnostic(rows[-1]))
        self.assertFalse(monitor_control.supported("video card 640"))

    def test_memory_reply_waits_for_the_complete_line(self):
        from unittest.mock import Mock
        for cmd in ('memory auto on', 'agent memory {}'):
            port = Mock()
            port.read.side_effect = [b'PIKOO_AGENT_MEMORY {"ok":', b'true}\n']
            usb = Mock()
            usb.ConsoleSerial.return_value = port
            with patch.dict('sys.modules', {'usb_serial': usb}), patch.object(
                    device.time, 'monotonic', side_effect=[0, 1, 1, 2, 3]):
                self.assertEqual(device.serial_response('fixture', cmd, 20),
                                 ['PIKOO_AGENT_MEMORY {"ok":true}'])
            port.close.assert_called_once()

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

        # The original v2 protocol returns a single line. V3 uses the same
        # first command, with a short checksum header and individually acked parts.
        snapshot = json.loads(data)
        snapshot['history'] = [{'text':'never export this'}]
        port.read_until.side_effect = [usb.SNAPSHOT + json.dumps(snapshot).encode()+b'\n']
        self.assertEqual(json.loads(usb.download(port, False))['history'], [])
        snapshot.update(episodes=[], history=[])
        def backup(rows):
            body = b'PIKOO3\n'+json.dumps(snapshot).encode()+b'\n'
            for item in rows:
                body += json.dumps(item).encode()+b'\n'
            return b'PIKOO3-SHA256 '+hashlib.sha256(body).hexdigest().encode()+b'\n'+body
        native = backup([dict(id='ep_1',type='lesson',title='星星'*100)])
        payload = usb.decode_backup(native)
        digest = native.partition(b'\n')[0].split()[1]
        replies = [b'begin %d '%len(payload)+digest]
        replies += [b'%d '%i + base64.b64encode(payload[i:i+192]) for i in range(0,len(payload),192)]
        replies.append(b'closed')
        port.read_until.side_effect = [usb.TRANSFER+v+b'\n' for v in replies]
        self.assertEqual(usb.download(port,False),native)
        self.assertEqual(json.loads(usb.decode_backup(native,True))['episodes'][0]['type'],'lesson')
        # Version is bound to both the envelope and the payload. A link
        # cannot be expressed as a fact or as an embedded legacy episode.
        linked = backup([dict(episode_id="ep_1",photo_uid="a"*32)])
        body4=linked.partition(b"\n")[2].replace(b"PIKOO3",b"PIKOO4")
        v4=b"PIKOO4-SHA256 "+hashlib.sha256(body4).hexdigest().encode()+b"\n"+body4
        self.assertEqual(usb.decode_backup(v4),body4)
        self.assertEqual(usb.backup_v3(native),native)
        unlinked = payload.replace(b"PIKOO3\n", b"PIKOO4\n", 1)
        recent = b"PIKOO4-SHA256 "+hashlib.sha256(unlinked).hexdigest().encode()+b"\n"+unlinked
        self.assertEqual(usb.backup_v3(recent),native)
        with self.assertRaisesRegex(SystemExit,"cannot be downgraded"):
            usb.backup_v3(v4)
        with self.assertRaises(SystemExit):
            usb.backup_v3(recent+b"\n")
        with self.assertRaisesRegex(SystemExit,"cannot be downgraded"):
            usb.decode_backup(v4,True)
        with self.assertRaises(SystemExit):
            usb.decode_backup(v4.replace(b"PIKOO4-SHA256",b"PIKOO3-SHA256"))
        for invalid in (native[:-1], native+b'x', native.replace(b'PIKOO3\n',b'PIKOO4\n')):
            with self.assertRaises(SystemExit):
                usb.decode_backup(invalid)
        for rows in ([dict(id='ep_1',goal='open-ended')], [dict(id=f'mem_{i}') for i in range(129)]):
            with self.assertRaises(SystemExit):
                usb.decode_backup(backup(rows),True)
        with patch.object(usb, 'transfer', side_effect=[b'ready',b'3']) as send:
            with self.assertRaises(SystemExit):
                usb.upload(port,payload)
            self.assertNotIn(b'memory commit', [call.args[1] for call in send.call_args_list])

    def test_migration_layout_and_private_backup(self):
        rows = [
            ('nvs',1,2,0x9000,0x10000),('phy_init',1,1,0x19000,0x1000),
            ('factory',0,0,0x20000,0x600000),('model',1,130,0x620000,0x400000),
            ('agent_secret',1,2,0xA20000,0x10000),('agent_data',1,2,0xA30000,0x40000),
            ('agent_memory',1,129,0xA70000,0x200000)]
        def table(items):
            raw = b''.join(struct.pack('<HBBII16sI',0x50AA,k,t,a,z,n.encode(),0)
                           for n,k,t,a,z in items)
            return raw+b'\xeb\xeb'+b'\xff'*14+hashlib.md5(raw,usedforsecurity=False).digest()
        target, previous = table(rows), table(rows[:-1])
        layout, old = device.partitions(target), device.partitions(previous)
        flash = bytearray(b'\xff'*device.FLASH_SIZE)
        flash[0x8000:0x8000+len(previous)] = previous
        device.validate_layout(layout,old,flash)
        with self.assertRaises(ValueError):
            device.partitions(target[:-1]+bytes([target[-1]^1]))
        with self.assertRaises(ValueError):
            device.validate_layout(layout,dict(old,alien=old['model']),flash)
        with self.assertRaises(ValueError):
            device.validate_layout(old)
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            tab, app = root/'table.bin',root/'app.bin'
            tab.write_bytes(target)
            app.write_bytes(b'fixture')
            writes=[]
            def operation(port,*args):
                if 'flash_id' in args:
                    return 'Detected flash size: 16MB'
                if 'read_flash' in args:
                    args[-2].write_bytes(flash)
                if 'write_flash' in args:
                    writes.append(args[args.index('write_flash')+1:])
            def export(args,check):
                Path(args[-1]).write_text('{"version":2,"history":[]}')
            def attempt(n):
                with patch.object(device,'esptool',side_effect=operation), patch.object(device.subprocess,'run',side_effect=export):
                    device.migrate('fixture',root/str(n),layout,[(0,app),(0x8000,tab),(0x20000,app)],'esp32s3-core')
            flash[0xC6FFFF]=0
            with self.assertRaises(ValueError):
                attempt(1)
            self.assertFalse(writes)
            flash[0xC6FFFF]=255
            attempt(2)
            self.assertEqual(writes,[('0x8000',tab,'0x20000',app)])
            full = device.checked_backup(root/'2')
            self.assertEqual(full.read_bytes(),flash)
            full.write_bytes(b'bad')
            with self.assertRaises(ValueError):
                device.checked_backup(root/'2')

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

    def test_search_only_preflight_and_local_usb_command(self):
        from configure import search_patch
        provider = dict(protocol='deepseek', direct=True, api_key='search-fixture',
                        url='https://api.deepseek.com/v1/tools/search')
        with tempfile.TemporaryDirectory() as tmp, patch.object(device, 'release_monitor') as release, \
                patch.object(device.subprocess, 'run') as run:
            path = Path(tmp) / 'search.json'
            cmd = ['device.py','configure','--port','/dev/fake','--search-file',str(path)]
            for bad in ('{}', '{"url":"one","url":"two"}', json.dumps(dict(provider,network={})),
                        json.dumps(dict(provider,api_key='')),json.dumps(dict(version=1,search=provider))):
                path.write_text(bad)
                with patch('sys.argv',cmd), self.assertRaises(ValueError):
                    device.main()
            path.write_text(json.dumps(provider))
            self.assertEqual(search_patch(path), {'search_patch': provider})
            with patch('sys.argv',cmd+['--dry-run']):
                device.main()
            release.assert_not_called()
            run.assert_not_called()
            with patch('sys.argv',cmd):
                device.main()
            commands = [c.args[0] for c in run.call_args_list]
            self.assertEqual(len(commands),2)
            self.assertEqual(commands[0][-3:],['provision','--search-file',str(path)])
            self.assertNotIn('search-fixture',str(commands))

    def test_agent_only_preflight_and_local_usb_command(self):
        template=Path(__file__).resolve().parents[1]/'examples/AGENT.example.md'
        cmd=['device.py','configure','--port','/dev/fake','--agent-file',str(template)]
        with patch.object(device,'release_monitor') as release, patch.object(device.subprocess,'run') as run:
            with patch('sys.argv',cmd+['--dry-run']):
                device.main()
            run.assert_not_called()
            release.assert_not_called()
            with patch('sys.argv',cmd):
                device.main()
            commands=[c.args[0] for c in run.call_args_list]
            self.assertEqual(len(commands),2)
            self.assertEqual(commands[0][-3:],['provision','--agent-file',str(template)])
            self.assertNotIn('--config',commands[0])
            self.assertIn('reboot',commands[1])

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
