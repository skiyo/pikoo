#!/usr/bin/env python3
"""Silent behavioral tests for the shared C++ Agent and provider adapters."""
import json, os, subprocess, sys, unittest
from pathlib import Path
from configure import validate, with_agent_file
BINARY=sys.argv.pop(1)

def config():
    c=json.loads((Path(__file__).resolve().parents[1]/'examples/device.example.json').read_text())
    c['live'].update(protocol='openai_live',url='wss://voice.fixture.test:9443/custom/live',api_key='fake-voice-key',model='fixture-live')
    c['llm'].update(protocol='openai_responses',url='https://reason.fixture.test/custom/reason',api_key='fake-reason-key',model='fixture-reason')
    c['search']=dict(enabled=True,protocol='tavily',url='https://search.fixture.test/custom/search',api_key='fake-search-key',extract_url='https://search.fixture.test/custom/extract')
    return c

class Core:
    def __init__(self):self.p=subprocess.Popen([BINARY],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
    def call(self,op,**kw):
        self.p.stdin.write(json.dumps(dict(op=op,**kw))+'\n');self.p.stdin.flush();line=self.p.stdout.readline()
        if not line:raise AssertionError('native driver exited')
        return json.loads(line)
    def close(self):
        self.p.stdin.close();self.p.stdout.close();assert self.p.wait(timeout=10)==0

def history():return [dict(type='message',role='user',content=[dict(type='input_text',text='请把测试条目加入购物清单，然后搜索新闻')])]
def tool(protocol,name,args,call='call-one'):
    f=dict(name=name,arguments=json.dumps(args,ensure_ascii=False))
    return dict(type='function_call',call_id=call,**f) if protocol=='openai_responses' else dict(type='function',id=call,function=f)
def response(protocol,tools=None,answer='已根据实际结果完成。'):
    if protocol=='openai_responses':return dict(status='completed',output=tools or [dict(type='message',role='assistant',content=[dict(type='output_text',text=answer)])])
    return dict(choices=[dict(finish_reason='tool_calls' if tools else 'stop',message=dict(role='assistant',content=None if tools else answer,**(dict(tool_calls=tools) if tools else {})))])

class Services(unittest.TestCase):
    def setUp(self):self.core=Core()
    def tearDown(self):self.core.close()
    def complete(self,r,value,status=200,now=101):return self.core.call('complete',token=r['token'],status=status,body=json.dumps(value),now=now)
    def start(self,c=None):
        c=c or config();self.assertTrue(self.core.call('configure',config=c)['valid'])
        return self.core.call('start',id='delegation-one',history=history(),now=100)['requests'][0]
    def test_private_name_guide_and_scoped_settings(self):
        template = Path(__file__).resolve().parents[1]/'examples/AGENT.example.md'
        c = with_agent_file(config(), template)
        c['agent'].update(city='HOME_CITY',country='HOME_COUNTRY',profile='- TEST_MEMBER，9岁')
        for proto in ('openai_responses','openai_chat_completions'):
            c['llm']['protocol']=proto
            self.assertTrue(self.core.call('configure',config=c)['valid'])
            def ask(words):
                h=[dict(role='user',content=[dict(type='input_text',text=words)])]
                return self.core.call('start',id='settings',history=h)['requests'][0]['body']
            live=json.loads(self.core.call('live_start')['send'][0])['session']['instructions']
            self.assertIn('Your name is Pikoo',live)
            body=json.loads(ask('给我讲个关于下雨的故事'))
            prompt=body['instructions'] if proto=='openai_responses' else body['messages'][0]['content']
            for guide in (live,prompt):
                for value in ('pī kū','pī kōu','tone 1 + tone 1','PEE-koo','全家一起想办法'):
                    self.assertIn(value,guide)
                for value in ('HOME_CITY','HOME_COUNTRY','TEST_MEMBER','pí kū','pí kù'):
                    self.assertNotIn(value,guide)
            for words in ['你好','记住我叫小雨','写一个关于默认城市的故事','不要说默认城市']:
                body=ask(words)
                for raw in ('HOME_CITY','HOME_COUNTRY','TEST_MEMBER'):
                    self.assertNotIn(raw,body)
            self.assertIn('HOME_CITY',ask('我的默认城市是哪座？'))
            self.assertNotIn('HOME_COUNTRY',ask('我的默认城市是哪座？'))
            self.assertIn('HOME_COUNTRY',ask('设置的国家是什么？'))
            self.assertNotIn('HOME_CITY',ask('设置的国家是什么？'))
            self.assertIn('TEST_MEMBER',ask('家里有谁'))
            self.assertNotIn('HOME_CITY',ask('家里有谁'))
            reader=self.core.call('live_start',reader=True)['send'][0]
            self.assertIn('verbatim',reader)
            self.assertNotIn('pī kū',reader)
            self.assertNotIn('TEST_MEMBER',reader)
        c['agent'].update(name='Mochi',pronunciation='mo chi',pronunciation_en='MOH-chee')
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        live=self.core.call('live_start')['send'][0]
        self.assertIn('MOH-chee',live)
        self.assertNotIn('pī kū',live)

    def test_weather_resolves_private_location_only_when_needed(self):
        c=config()
        c['agent'].update(city='Harbor',country='Testland',timezone='UTC+08:00')
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        def forecast(words,city,prior=None):
            h=[dict(role='user',content=t) for t in ([prior,words] if prior else [words])]
            req=self.core.call('start',id='wx',history=h,now=100)['requests'][0]
            self.assertNotIn('Harbor',req['body'])
            self.assertNotIn('Testland',req['body'])
            action=tool('openai_responses','weather_forecast',dict(city=city,days=1))
            return self.complete(req,response('openai_responses',[action]))['requests'][0]
        req=forecast('明天天气怎么样','')
        self.assertEqual(req['url'],c['search']['url'])
        self.assertIn('Harbor, Testland',json.loads(req['body'])['query'])
        for req in (forecast('明天杭州天气怎么样','杭州'),
                    forecast('明天天气怎么样','杭州','我们要去杭州')):
            self.assertIn('杭州',json.loads(req['body'])['query'])
            self.assertNotIn('Testland',req['body'])
        self.assertIn('city_required',forecast('明天天气怎么样','Unknown')['body'])
        self.assertIn('city_required',forecast('明天天气怎么样',None)['body'])
        c['agent']['city']=''
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        self.assertIn('city_required',forecast('明天天气怎么样','')['body'])

    def test_reject_bad_private_settings_on_device(self):
        for k,n in (('pronunciation',64),('pronunciation_en',64),('country',64),('city',96)):
            for v,ok in [('a'*n,True),('a'*(n+1),False),('x\nz',False),(None,False),(23,False)]:
                c=config()
                c['agent'][k]=v
                with self.subTest(key=k,value=v):
                    self.assertEqual(self.core.call('validate',config=c)['valid'],ok)

    def test_live_city_followup_is_short_and_session_scoped(self):
        c = config()
        c['agent'].update(city='HOME_CITY',country='HOME_COUNTRY')
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        def start(at):
            self.core.call('live_start',now=at)
            self.core.call('receive',message=dict(type='session.started'),now=at+1)
        def say(words,at):
            self.core.call('receive',message=dict(type='session.input_transcript.delta',
                           event_id=str(at),delta=words),now=at)
            self.core.call('receive',message=dict(type='decision.event',source_event_id=str(at),
                           source_event_type='session.input_transcript.delta',
                           event=dict(type='decision.completed',decision=dict(
                           answers=[dict(name='interaction',choice='addressed')]))),now=at+1)
        def delegated(words,at):
            say(words,at)
            msg=dict(type='session.delegation.created',delegation=dict(id=str(at),target='client'))
            return self.core.call('receive',message=msg,now=at+2)['requests'][0]['body']
        start(1)
        say('我们明天去杭州',100)
        self.assertIn('杭州',delegated('那边天气怎么样',3100))
        self.assertNotIn('杭州',delegated('说说火星',6100))
        say('我们明天去学校PRIVATE',9100)
        self.assertNotIn('PRIVATE',delegated('天气怎么样',12100))
        say('我们明天去苏州',15100)
        start(18000)
        self.assertNotIn('苏州',delegated('明天天气怎么样',18100))
        for at,words in enumerate(['不要查天气','How does the brain work?',
                                   'When does the train leave?', '写一首下雨的诗'], 8):
            body = delegated(words,at*3000)
            self.assertNotIn('weather_forecast',[t['name'] for t in json.loads(body)['tools']])
            self.assertNotIn('HOME_CITY',body)

    def test_trace_is_bounded_and_redacted(self):
        self.core.call('configure', config=config())
        for i in range(40):
            self.core.call('live_start', now=100 + i*10)
        self.core.call('receive', message=dict(type='session.started', session=dict(
            audio=dict(format=dict(type='audio/pcm', rate=16000)))), now=491)
        self.core.call('receive', message=dict(type='session.input_transcript.delta',
                       event_id='private-id', delta='private-content'), now=492)
        summary = self.core.call('status')
        self.assertEqual(summary['session_id'], 40)
        self.assertEqual(summary['last_session_phase'], 'live_ready')
        trace = self.core.call('session trace')
        events = trace.pop('events')
        self.assertEqual(summary, trace)
        self.assertTrue(trace['simulated'])
        self.assertEqual(len(events), 64)
        self.assertEqual(events[-1]['event'], 'live_ready')
        for secret in ('snapshot', 'requests', 'private-', 'fake-voice-key'):
            self.assertNotIn(secret, str([trace, events]))

    def test_catalog_matches_board_manifests_and_both_provider_formats(self):
        base = Path(__file__).resolve().parents[1] / 'firmware'
        board = os.getenv('PIKOO_SIM_BOARD', 'waveshare-audio-v1.1')
        profile = json.loads((base / 'boards' / (board + '.json')).read_text())
        bindings = {}
        for path in sorted(base.glob('*/*/plugin.json')):
            data = json.loads(path.read_text())
            skill = path.with_name('SKILL.md').read_text().replace(
                '@PIKOO_DEFAULT_GAIN_DB@', '-6' if profile['interaction'] == 'camera_companion' else '-24')
            bindings[data['id']] = (data, skill)
        for proto in ('openai_responses', 'openai_chat_completions'):
            c = config()
            c['llm']['protocol'] = proto
            request = json.loads(self.start(c)['body'])
            message = (request['instructions'] if proto == 'openai_responses'
                       else request['messages'][0]['content'])
            catalog = self.core.call('catalog')
            caps = catalog['device']['capabilities']
            declared = set()
            for name, (manifest, skill) in bindings.items():
                if name == 'eyes' and profile['display_view'] != 'eyes':
                    self.assertNotIn('eyes', caps)
                    self.assertNotIn(skill, message)
                    continue
                info = caps[name]
                self.assertEqual(info['permission'], manifest['permission'])
                self.assertEqual(info['dependencies'], manifest['dependencies'])
                ready = info['state'] in ('ready', 'not_probed')
                self.assertEqual(info['actions'], manifest['actions'] if ready else [])
                self.assertEqual(message.count(skill), int(ready), name)
                self.assertEqual(catalog['skills'].count(skill), int(ready), name)
                if ready:
                    declared.update(manifest['tools'])
            self.assertEqual({tool['name'] for tool in catalog['tools']}, declared)
            if board == 'esp32s3-core':
                self.assertNotIn('web_search', declared)
                self.assertFalse(any(t['name'].startswith('body_') for t in catalog['tools']))
            self.assertNotIn('# Example', message)
            self.assertNotIn('@PIKOO_', message)
            self.assertEqual('eyes' in caps, profile['display_view'] == 'eyes')

    def test_plugin_reconfiguration_removes_skills_and_tools(self):
        c = config()
        self.start(c)
        c['plugins'] = {name: {'enabled': False}
                        for name in ['audio', 'display', 'rgb', 'volume', 'camera', 'wifi']}
        body = json.loads(self.start(c)['body'])
        catalog = self.core.call('catalog')
        for name in ('body_set_audio', 'body_perform', 'camera_control', 'rgb_control',
                     'body_set_display', 'display_power', 'weather_forecast',
                     'web_search', 'read_webpage'):
            self.assertNotIn(name, [tool['name'] for tool in catalog['tools']])
        for heading in ('Speaker volume', '# Camera', '# Display', '# Eyes', '# RGB',
                        '# Wake', '# Audio', '# Interaction', '# Touch', '# Wi-Fi', '# Search'):
            self.assertNotIn(heading, body['instructions'])
        self.assertIn('# Memory', body['instructions'])
        self.assertNotIn('# SD card', body['instructions'])

    def test_camera_never_sends_a_simulated_frame(self):
        if os.getenv('PIKOO_SIM_BOARD', 'waveshare-audio-v1.1') != 'waveshare-audio-v1.1':
            self.skipTest('The camera requires the Audio Board fixture')
        c = config()
        self.assertTrue(self.core.call('configure', config=c)['valid'])
        for action, error in [('capture', 'permission_denied'), ('upload', 'permission_denied')]:
            with self.subTest(action=action):
                r = self.core.call('start', id=action, now=100,
                                   history=[dict(role='user', content='Take a photo and send it')])['requests'][0]
                out = self.complete(r, response('openai_responses', [
                    tool('openai_responses', 'camera_control', dict(action=action), call=action)]))
                self.assertEqual([req['url'] for req in out['requests']], [c['llm']['url']])
                item = json.loads(out['requests'][0]['body'])['input'][-1]
                self.assertEqual(json.loads(item['output'])['error'], error)

    def test_bilingual_audio_board_tool_receipts(self):
        if os.getenv('PIKOO_SIM_BOARD', 'waveshare-audio-v1.1') != 'waveshare-audio-v1.1':
            self.skipTest('Full registry needs the Audio Board fixture')
        c = config()
        self.assertTrue(self.core.call('configure', config=c)['valid'])
        calls = [
            ('device_capabilities', 'What can you do?', '你能做什么？', {}),
            ('device_status', 'Is the microphone active?', '麦克风开着吗？', {}),
            ('body_get_state', 'What is the brightness?', '当前亮度？', {}),
            ('family_list', 'Add rice to my shopping list', '把大米加入购物清单', dict(group='shopping', operation='add', entry='rice')),
            ('memory_save', 'Remember that Lin likes cats', '记住小林喜欢猫', dict(type='preference', subject='Lin', value='Lin likes cats')),
            ('memory_search', 'What does Lin like?', '小林喜欢什么？', dict(query='Lin')),
            ('memory_list', 'List my preferences', '列出我的偏好', dict(type='preference')),
            ('memory_update', 'Update the Lin likes cats memory to dogs', '把小林喜欢猫的记忆改成小林喜欢狗', dict(value='dogs')),
            ('memory_forget', 'Forget the dogs memory', '忘掉小林喜欢狗这条记忆', {}),
            ('memory_clear', 'I confirm, clear all memories', '确认清空记忆', dict(confirmed=True)),
            ('body_set_audio', 'A bit louder', '大声一点', dict(mode='delta_db', value=3)),
            ('body_set_display', 'Make the screen brighter', '屏幕亮一点', dict(mode='delta_percent', value=10)),
            ('body_perform', 'Stop speaking', '停止说话', dict(action='stop_speaking')),
            ('display_power', 'Turn on the screen', '打开屏幕', dict(action='on')),
            ('rgb_control', 'Turn off the idle light', '关掉待机灯', dict(idle_percent=0)),
            ('camera_control', 'Open the camera', '打开相机', dict(action='open')),
            ('clock_now', 'What time is it?', '几点了？', {}),
            ('weather_forecast', 'Will it rain in Shanghai tomorrow?', '明天 Shanghai 会下雨吗？', dict(city='Shanghai', days=1)),
            ('web_search', 'Find the ESP-IDF repository', '搜索 ESP-IDF 仓库', dict(query='ESP-IDF')),
            ('read_webpage', 'Read https://example.org/', '读一下 https://example.org/', dict(url='https://example.org/')),
        ]
        self.assertEqual({row[0] for row in calls},
                         {t['name'] for t in self.core.call('catalog')['tools']})
        proto = 'openai_responses'
        for lang in (1, 2):
            mid = None
            for row in calls:
                name, user, args = row[0], row[lang], dict(row[3])
                if lang == 2:
                    if name == 'family_list':
                        args.update(entry='大米')
                    if name == 'memory_save':
                        args.update(subject='小林', value='小林喜欢猫')
                    if name == 'memory_search':
                        args.update(query='小林')
                    if name == 'memory_update':
                        args.update(value='小林喜欢狗')
                with self.subTest(name=name, lang=lang):
                    if name in ('memory_update', 'memory_forget'):
                        self.assertTrue(mid, "memory_save must succeed in this language first")
                        args['id'] = mid
                    key = name + str(lang)
                    if name == 'memory_clear':
                        first = 'clear all memories' if lang == 1 else '清空记忆'
                        ask = self.core.call('start', id=key+'-ask', now=90,
                                             history=[dict(role='user', content=first)])
                        self.assertFalse(ask['requests'])
                        self.assertIn('confirm', str(ask['replies']))
                    history = [dict(role='user', content=user)]
                    r = self.core.call('start', id=key, history=history, now=100)['requests'][0]
                    self.assertIn(name, [t['name'] for t in json.loads(r['body'])['tools']])
                    out = self.complete(r, response(proto, [tool(proto, name, args, call=key)]))
                    if name in ('camera_control', 'display_power'):
                        self.assertFalse(out['requests'])
                        out = self.core.call('tick', now=120)
                    if name in ('web_search', 'read_webpage', 'weather_forecast'):
                        service = out['requests'][0]
                        self.assertIn(service['url'], [c['search']['url'], c['search']['extract_url']])
                        out = self.complete(service, dict(results=[dict(
                            title='fixture', url='https://example.org/',
                            content='test result', raw_content='test extract')]), now=120)
                    item = json.loads(out['requests'][0]['body'])['input'][-1]
                    self.assertEqual(item['call_id'], key)
                    receipt = json.loads(item['output'])
                    self.assertNotIn('error', receipt)
                    if name == 'memory_save':
                        mid = receipt['id']
                    if name in ('body_set_audio', 'body_set_display', 'rgb_control',
                                'camera_control', 'display_power'):
                        self.assertTrue(receipt['applied'])
                    if name == 'camera_control':
                        self.assertEqual(receipt['state'], 'preview')

    def test_openai_default_configuration_and_search_citations(self):
        c = config()
        for service in ('live', 'llm'):
            del c[service]['protocol']
        c['search'] = dict(url='https://search.fixture.test/v1/responses',
                           model='fixture-search', api_key='fake-search-key')
        request = self.start(c)
        reasoning = self.complete(request, response('openai_responses', [
            tool('openai_responses', 'web_search', dict(query='新闻'))
        ]))
        search = reasoning['requests'][0]
        self.assertEqual(search['url'], c['search']['url'])
        body = json.loads(search['body'])
        self.assertEqual(body['model'], c['search']['model'])
        self.assertEqual(body['tools'], [{'type': 'web_search'}])
        self.assertEqual(body['tool_choice'], 'required')
        provider = response('openai_responses', [
            dict(type='web_search_call', status='completed'),
            dict(type='message', role='assistant', content=[
                dict(type='output_text', text='今日新闻', annotations=[
                    dict(type='url_citation', url='https://weather.fixture.test',
                         title='Forecast')
                ])
            ])
        ])
        result = self.complete(search, provider)
        self.assertIn('https://weather.fixture.test', result['requests'][0]['body'])

    def test_deepseek_search_minimal_request_and_bounded_results(self):
        for protocol in ('openai_responses', 'openai_chat_completions'):
            c = config()
            c['llm']['protocol'] = protocol
            c['network'] = {'proxy_url': 'https://proxy.fixture.test'}
            c['search'] = dict(protocol='deepseek', direct=True, api_key='fake-search-key',
                               url='https://api.deepseek.com/v1/tools/search')
            validate(c)
            request = self.start(c)
            call = tool(protocol, 'web_search', dict(query='新闻'))
            search = self.complete(request, response(protocol, [call]))['requests'][0]
            self.assertEqual(search['authorization'], 'Bearer fake-search-key')
            self.assertEqual(search['url'], c['search']['url'])
            self.assertEqual(json.loads(search['body']), dict(query='新闻', count=3, need_content=False))
            self.assertEqual(search['deadline'], 8101)
            page = dict(type='text', results=[
                dict(title='Example', url='https://source.fixture.test/1', summary='第一条摘要',
                     snippet='unused_snippet', content='private_page_body'),
                dict(title='Other', url='https://source.fixture.test/2', snippet='另一条短摘要'),
                dict(url='javascript:invalid', summary='unsafe_link')])
            final = self.complete(search, page)['requests'][0]
            self.assertEqual(final['url'], c['llm']['url'])
            self.assertEqual(final['authorization'], 'Bearer fake-reason-key')
            for value in ('第一条摘要','另一条短摘要','https://source.fixture.test/1'):
                self.assertIn(value, final['body'])
            for value in ('unused_snippet','private_page_body','unsafe_link','fake-search-key'):
                self.assertNotIn(value, final['body'])
            self.assertTrue(self.complete(final, response(protocol))['replies'])

    def test_deepseek_fragment_only_citations(self):
        # A complete result page can consist of text-fragment links. None
        # should be mistaken for an invalid API endpoint or a tool failure.
        for protocol in ('openai_responses', 'openai_chat_completions'):
            c = config()
            c['llm']['protocol'] = protocol
            c['search'] = dict(protocol='deepseek', direct=True, api_key='fake-search-key',
                               url='https://api.deepseek.com/v1/tools/search')
            first = self.start(c)
            call = tool(protocol, 'web_search', dict(query='Saturn rings'))
            search = self.complete(first, response(protocol, [call]))['requests'][0]
            links = ['https://source.fixture.test/rings',
                     'https://source.fixture.test/planet?offset=5&item=a%23b',
                     'https://source.fixture.test/orbit/']
            results = [dict(url=url+fragment, title='Saturn', summary='Result '+str(i))
                       for i, (url, fragment) in enumerate(zip(links, (
                           '#:~:text=planetary%20rings', '#section', '#')))]
            final = self.complete(search, dict(type='text', results=results))['requests'][0]
            payload = json.loads(final['body'])
            if protocol == 'openai_responses':
                data = payload['input'][-1]['output']
            else:
                data = payload['messages'][-1]['content']
            rows = json.loads(data)['results']
            self.assertEqual([r['url'] for r in rows], links)
            self.assertEqual([r['content'] for r in rows], [r['summary'] for r in results])
            self.assertTrue(self.complete(final, response(protocol))['replies'])

    def test_deepseek_invalid_settings_and_provider_errors(self):
        c = config()
        search = dict(protocol='deepseek', direct=True, api_key='dedicated-fixture',
                      url='https://api.deepseek.com/v1/tools/search')
        for invalid in (dict(direct='on'),dict(api_key=''),dict(api_key='fake-voice-key'),
                        dict(api_key='fake-reason-key'),dict(protocol='tavily'),
                        dict(url=search['url']+'?x'),dict(url=search['url']+'#section'),
                        dict(url='https://api.deepseek.com.example/v1/tools/search'),
                        dict(extract_url='https://api.deepseek.com/v1/tools/content')):
            c['search'] = dict(search, **invalid)
            with self.assertRaises(ValueError):
                validate(c)
            self.assertFalse(self.core.call('configure',config=c)['valid'])
        c['search'] = search
        for code, page, expected in [
            (200, dict(type='image',results=[]),'invalid_search_response'),
            (200, dict(type='text',results=[{'snippet':'no-url'}]),'invalid_search_response'),
            (200, dict(type='text',results=[
                dict(url=u, summary='private_provider_message') for u in
                ('http://example.org/#insecure', 'javascript:alert(0)#https://example.org',
                 'https://user@example.org/a#ref', 'https://#bad')]), 'invalid_search_response'),
            (429, {'error':'private_provider_message'},'search_unavailable')]:
            first = self.start(c)
            call = tool('openai_responses','web_search',dict(query='新闻'))
            r = self.complete(first,response('openai_responses',[call]))['requests'][0]
            final = self.complete(r,page,status=code)['requests'][0]
            self.assertIn(expected,final['body'])
            self.assertNotIn('private_provider_message',final['body'])
            self.assertEqual(final['url'],c['llm']['url'])

    def test_english_default_chinese_configuration_and_stop_commands(self):
        for language in (None,'en','zh-CN'):
            c=config()
            if language is None:c.pop('agent')
            else:c['agent']['language']=language
            validate(c);self.assertTrue(self.core.call('configure',config=c)['valid'])
            out=self.core.call('live_start',now=100)
            self.assertIn('Reply in '+(language or 'en'),json.loads(out['send'][0])['session']['instructions'])
        for phrase,interrupt in [('Stop talking',True),('Please pause',True),('hold on',True),("don't stop",False),('do not pause',False),('stopwatch',False),('waitress',False),('停一下',True),('不要停',False)]:
            self.core.call('configure',config=config());self.core.call('live_start',now=100)
            self.core.call('receive',message=dict(type='session.started',session=dict(audio=dict(format=dict(type='audio/pcm',rate=16000)))),now=101)
            self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id='stop-test',delta=phrase),now=110)
            out=self.core.call('receive',message=dict(type='decision.event',source_event_id='stop-test',source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice='interrupt')]))),now=111)
            self.assertEqual(any(json.loads(x)['type']=='session.instructions.append' for x in out['send']),interrupt,phrase)
    def test_split_destructive_request_preserves_ignored_negation(self):
        self.core.call('configure', config=config())
        self.core.call('live_start', now=100)
        self.core.call('receive', message=dict(type='session.started'), now=101)
        def fragment(key, words, decision, at):
            self.core.call('receive', message=dict(type='session.input_transcript.delta',
                           event_id=key, delta=words), now=at)
            self.core.call('receive', now=at+1, message=dict(type='decision.event',
                           source_event_id=key, source_event_type='session.input_transcript.delta',
                           event=dict(type='decision.completed', decision=dict(
                           answers=[dict(name='interaction', choice=decision)]))))
        fragment('head', '删除购物清单里的牛奶', 'addressed', 110)
        early = self.core.call('receive', now=130, message=dict(type='session.delegation.created',
                               delegation=dict(id='split', target='client')))
        self.assertFalse(early['requests'])
        fragment('tail', '不，我只是举例', 'ignore', 170)
        request = self.core.call('tick', now=2700)['requests'][0]
        self.assertIn('不，我只是举例', request['body'])
        wrong = tool('openai_responses', 'family_list',
                     dict(group='shopping', operation='remove', entry='牛奶'))
        out = self.complete(request, response('openai_responses', [wrong]), now=2710)
        self.assertIn('permission_denied', out['requests'][0]['body'])

    def test_spoken_episode_and_scoped_context_after_restart(self):
        c = config()
        c['agent']['profile'] = 'PRIVATE_HOUSEHOLD'
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        start = self.core.call('live_start', now=1)
        self.assertNotIn('PRIVATE_HOUSEHOLD',str(start))
        self.core.call('receive',message=dict(type='session.started'),now=2)
        def ask(words, key, at):
            self.core.call('receive',message=dict(type='session.input_transcript.delta',
                           event_id=key,delta=words),now=at)
            self.core.call('receive',message=dict(type='decision.event',source_event_id=key,
                           source_event_type='session.input_transcript.delta',
                           event=dict(type='decision.completed',decision=dict(
                           answers=[dict(name='interaction',choice='addressed')]))),now=at+1)
        ask('讲个故事','a',10)
        self.core.call('receive',message=dict(type='session.output_transcript.delta',
                       delta='《月亮桥》。小兔捡到了金钥匙，还没打开山洞。', start_ms=500,end_ms=1500),now=120)
        pending = self.core.call('playback',samples=16000,voiced=True,epoch=2,pending=16000,now=200)
        self.assertNotIn('金钥匙',pending['snapshot'])
        self.core.call('playback',epoch=2,pending=0,now=1700)
        ended = self.core.call('live_end',explicit=True,now=1900)
        snapshot = json.loads(ended['snapshot'])
        self.assertEqual(snapshot['history'],[])
        self.assertEqual(snapshot['episodes'][0]['title'],'月亮桥')
        self.assertNotIn('月亮桥',str(self.core.call('memory_status')))
        self.assertTrue(self.core.call('snapshot_load',snapshot=ended['snapshot'])['loaded'])
        first = self.core.call('live_start',now=3000)
        self.assertNotIn('月亮桥',str(first['send']))
        self.core.call('receive',message=dict(type='session.started'),now=3001)
        ask('接着讲','b',3100)
        delegated = self.core.call('receive',message=dict(type='session.delegation.created',
                        delegation=dict(id='resume',target='client')),now=3200)
        req = delegated['requests'][0]
        self.assertIn('金钥匙',req['body'])
        self.assertNotIn('PRIVATE_HOUSEHOLD',req['body'])
        self.assertNotIn('讲个故事',req['body'])
        def reason(words):
            return self.core.call('start',id='next',now=4000,history=[dict(role='user',content=words)])
        self.assertIn('PRIVATE_HOUSEHOLD',reason('家里有谁')['requests'][0]['body'])
        self.assertNotIn('PRIVATE_HOUSEHOLD',reason('讲一个关于家庭成员的故事')['requests'][0]['body'])
        self.assertIn('Offer to continue once',reason('我们干什么呀')['requests'][0]['body'])
        self.assertNotIn('Offer to continue once',reason('我们干什么呀')['requests'][0]['body'])
        self.assertFalse(reason('别记住这件事')['requests'])
        self.assertFalse(reason('把所有故事记忆清空')['requests'])
        result=self.core.call('start',id='confirm-stories',now=4500,
                              history=[dict(role='user',content='确认清空所有故事记忆')])
        self.assertFalse(result['requests'])
        self.assertEqual(json.loads(result['snapshot'])['episodes'],[])

    def test_household_roles_and_private_terms(self):
        c = config()
        c['agent']['profile'] = ('- MemberA，称谓=爸爸\n- MemberB，称谓=妈妈\n'
                                 '- ChildA，称谓=哥哥，8岁\n- ChildB，称谓=弟弟，5岁\n'
                                 '- 仅本机，TEST_DISTRICT，TEST_HOME')
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        def ask(words):
            h = [dict(role='user',content=words)]
            body = self.core.call('start',id='profile',history=h)['requests'][0]['body']
            for private in ['TEST_HOME','TEST_DISTRICT','称谓=']:
                self.assertNotIn(private,body)
            return body
        self.assertIn('MemberA',ask('爸爸叫什么名字'))
        self.assertIn('MemberB',ask('妈妈是谁'))
        self.assertIn('哥哥',ask('ChildA是谁'))
        self.assertNotIn('8岁',ask('哥哥叫什么'))
        for word,years in [('哥哥几岁','8岁'),('弟弟多大','5岁')]:
            body=ask(word)
            self.assertIn(years,body)
            for private in ['ChildA','ChildB','MemberA','MemberB']:
                self.assertNotIn(private,body)
        for word in ['家里有谁','我们家有几口人']:
            body=ask(word)
            for label in ['妈妈','爸爸','哥哥','弟弟']:
                self.assertIn(label,body)
            for private in ['仅本机','ChildA','MemberA','8岁','5岁']:
                self.assertNotIn(private,body)
        for word in ['不要告诉我哥哥叫什么','讲个爸爸是谁的故事','仅本机是谁',
                     '查一下我们家住在哪儿','把弟弟的名字发送出去','翻译爸爸叫什么']:
            self.assertNotIn('Read-only developer household facts',ask(word))

    def test_live_only_recall_and_scoped_name(self):
        c = config()
        c['agent']['profile']='- 小雨，6岁\n- 其他人，HIDDEN'
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        def reason(words):
            return self.core.call('start',id='private',now=200,history=[dict(role='user',content=words)])['requests'][0]
        self.assertIn('6岁',reason('小雨几岁')['body'])
        self.assertNotIn('HIDDEN',reason('小雨几岁')['body'])
        self.assertNotIn('6岁',reason('给我讲个关于小雨的故事')['body'])
        city = reason('记住我的默认城市是苏州')
        self.complete(city,response('openai_responses',[tool('openai_responses','memory_save',
                           dict(type='profile',key='default_city',value='苏州'),call='city')]),now=210)
        self.assertIn('苏州',reason('明天天气怎么样')['body'])
        self.assertNotIn('苏州',reason('讲个下雨的故事')['body'])
        save = reason('记住我叫小雨')
        self.assertNotIn('苏州',save['body'])
        self.assertNotIn('weather_forecast',[t['name'] for t in json.loads(save['body'])['tools']])
        self.complete(save,response('openai_responses',[tool('openai_responses','memory_save',
                           dict(type='fact',value='我叫小雨'))]),now=220)
        self.assertIn('我叫小雨',reason('我叫什么')['body'])
        self.assertNotIn('我叫小雨',reason('给我讲个故事')['body'])
        c.pop('llm')
        self.assertTrue(self.core.call('configure',config=c)['valid'])
        ep=dict(id='ep_1',source='automatic',type='story',title='Moon bridge',seq=1,
                summary='A rabbit',progress='Found a key',status='unfinished',
                revision=1,sessions=1,tags=[],characters=[])
        snap=dict(version=2,sequence=1,memory=[],shopping=[],todo=[],history=[],calls=[],episodes=[ep])
        self.assertTrue(self.core.call('snapshot_load',snapshot=json.dumps(snap))['loaded'])
        self.core.call('live_start',now=1)
        self.core.call('receive',message=dict(type='session.started'),now=2)
        self.core.call('receive',message=dict(type='session.input_transcript.delta',
                       event_id='r',delta='Continue the story'),now=10)
        self.core.call('receive',message=dict(type='decision.event',source_event_id='r',
                       source_event_type='session.input_transcript.delta',
                       event=dict(type='decision.completed',decision=dict(
                       answers=[dict(name='interaction',choice='addressed')]))),now=20)
        live=self.core.call('tick',now=3000)
        self.assertIn('Found a key',str(live['send']))
        self.assertFalse(live['requests'])

    def test_memory_requires_matching_evidence_and_record(self):
        self.core.call('configure', config=config())
        def call(key, user, op, **args):
            r = self.core.call('start', id=key, now=100,
                               history=[dict(role='user', content=user)])['requests'][0]
            out = self.complete(r, response('openai_responses', [
                tool('openai_responses', 'memory_'+op, args, call=key)]), now=102)
            item = json.loads(out['requests'][0]['body'])['input'][-1]
            return json.loads(item['output']), json.loads(out['snapshot'])['memory']
        rabbit, _ = call('a','记住小兔找钥匙','save',value='小兔找钥匙')
        dog, records = call('b','记住小狗找骨头','save',value='小狗找骨头')
        for key, user, op, args in [
            ('c','删掉小兔找钥匙的记忆','forget',dict(id=dog['id'])),
            ('d','把小兔找钥匙的记忆改成小兔画画','update',dict(id=dog['id'],value='小兔画画')),
            ('e','请记住小兔喜欢月亮','save',dict(value='小猫喜欢火星')),
            ('f','讲一个宇宙故事','list',{}),
            ('g','What does Lin like?', 'search', dict(query='小狗')),
            ('h','假如我说记住我的名字','save',dict(value='我的名字')),
            ('i','记住小兔喜欢月亮','save',dict(value='小兔喜欢月亮',subject='小狗')),
            ('j','记住我不吃辣','save',dict(value='吃辣')),
        ]:
            receipt, after = call(key, user, op, **args)
            self.assertIn('error', receipt, key)
            self.assertEqual(records, after)
        same, after = call('k','记住小兔找钥匙','save',value='小兔找钥匙')
        self.assertEqual(same['id'], rabbit['id'])
        self.assertEqual(records, after)
        _, after = call('l','请记住我不吃辣','save',value='我不吃辣')
        self.assertEqual(after[-1]['value'], '我不吃辣')
        _, after = call('m','删掉小兔找钥匙的记忆','forget',id=rabbit['id'])
        self.assertEqual(after[0]['id'], dog['id'])
        self.assertEqual(len(after), 2)

    def test_list_changes_bind_complete_arguments(self):
        self.check_list_arguments('openai_responses')

    def test_chat_list_changes_bind_complete_arguments(self):
        self.check_list_arguments('openai_chat_completions')

    def check_list_arguments(self, protocol):
        cfg=config()
        cfg['llm']['protocol']=protocol
        self.assertTrue(self.core.call('configure', config=cfg)['valid'])
        def act(key, words, op, entry, expected, replacement=None, denied=False):
            args = dict(group='shopping', operation=op, entry=entry)
            if replacement:
                args['replacement'] = replacement
            started = self.core.call('start', id=key, now=100,
                                 history=[dict(role='user', content=words)])
            req=started['requests'][0]
            out = self.complete(req, response(protocol, [
                tool(protocol, 'family_list', args, call=key)]))
            body = json.loads(out['requests'][0]['body'])
            data = body['input'][-1]['output'] if protocol=='openai_responses' else body['messages'][-1]['content']
            receipt = json.loads(data)
            if denied:
                self.assertEqual(json.loads(started['snapshot']),json.loads(out['snapshot']))
            self.assertEqual('error' in receipt, denied, (words, receipt))
            self.assertEqual(expected, json.loads(out['snapshot'])['shopping'])
        pair = ['牛奶', '牛奶糖']
        act('milk', '在购物清单加上牛奶。', 'add', '牛奶', pair[:1])
        act('candy', '把牛奶糖加入购物清单', 'add', '牛奶糖', pair)
        act('short', '购物清单里删除牛奶糖', 'remove', '牛奶', pair, denied=True)
        act('wrong', '请把草莓加入购物清单', 'add', '西瓜', pair, denied=True)
        act('wrongnew', '购物清单里的牛奶改成豆浆', 'replace', '牛奶', pair, '购物', True)
        act('wrongold', '购物清单里的牛奶糖改成豆浆', 'replace', '牛奶', pair, '豆浆', True)
        act('correct', '购物清单里的牛奶改成豆浆', 'replace', '牛奶', ['豆浆','牛奶糖'], '豆浆')
        act('delete', '购物清单里删除牛奶糖', 'remove', '牛奶糖', ['豆浆'])
        act('en', 'Please add milk powder to my shopping list.', 'add', 'milk powder', ['豆浆','milk powder'])
        act('bad_en', 'Remove milk powder from my shopping list', 'remove', 'milk', ['豆浆','milk powder'], denied=True)
        act('suffix', 'Remove milk powder from my shopping list', 'remove', 'powder', ['豆浆','milk powder'], denied=True)
        act('en2', 'Replace milk powder with rice on my shopping list', 'replace', 'milk powder', ['豆浆','rice'], 'rice')
        act('case', 'Add Rice to my shopping list', 'add', 'Rice', ['豆浆','rice'], denied=True)
        restored = dict(version=2,sequence=1,memory=[],shopping=['豆浆','rice','Rice'],
                        todo=[],history=[],calls=[],episodes=[])
        self.assertTrue(self.core.call('snapshot_load', snapshot=json.dumps(restored))['loaded'])
        act('ambiguous', 'Remove rice from my shopping list', 'remove', 'rice', ['豆浆','rice','Rice'], denied=True)

    def test_wrong_action_never_grants_bulk_permission(self):
        self.core.call('configure', config=config())
        def start(key, utterance, now=100):
            return self.core.call('start', id=key, now=now, history=[
                dict(role='user', content=utterance)])
        def wrong(key, words, name, args, now=100):
            req = start(key, words, now)['requests'][0]
            out = self.complete(req, response('openai_responses', [
                tool('openai_responses', name, args, call=key)]), now=now+1)
            item = json.loads(out['requests'][0]['body'])['input'][-1]
            return json.loads(item['output']), json.loads(out['snapshot'])
        save, seeded = wrong('seed', '记住我喜欢猫', 'memory_save', dict(value='我喜欢猫'))
        self.assertIn('id', save)
        clear = dict(confirmed=True)
        for i, words in enumerate(('我不确认清空记忆', '我不 确认清空记忆', '确认清空记忆',
                                   '如果我说确认清空记忆', '她说确认清空记忆', '先别清空记忆',
                                   'I do not confirm clearing memories')):
            receipt, state = wrong('deny'+str(i), words, 'memory_clear', clear)
            self.assertIn('error', receipt)
            self.assertEqual(seeded['memory'], state['memory'])
        add = dict(group='shopping', operation='add', entry='猫粮')
        wrong('add', '请把猫粮加入购物清单', 'family_list', add)
        for i, words in enumerate(('我的购物清单里有什么', '把猫粮加入购物清单', '别删掉购物清单里的猫粮',
                                   '我想知道购物清单有没有猫粮', 'what is in my shopping list')):
            receipt, state = wrong('list'+str(i), words, 'family_list', dict(add, operation='remove'))
            self.assertIn('error', receipt)
            self.assertEqual(['猫粮'], state['shopping'])
        for i, words in enumerate(('先别打开相机', '我不打算待机', '小熊说打开相机', '假设你待机')):
            camera = '相机' in words
            receipt, _ = wrong('body'+str(i), words, 'camera_control' if camera else 'body_perform',
                               dict(action='open' if camera else 'sleep'))
            self.assertIn('error', receipt)
        start('arm', '清空记忆')
        self.core.call('live_start', now=110)
        receipt, _ = wrong('other', '确认清空记忆', 'memory_clear', clear, 150)
        self.assertIn('error', receipt)
        start('arm2', '清空记忆')
        receipt, _ = wrong('late', '确认清空记忆', 'memory_clear', clear, 30100)
        self.assertIn('error', receipt)
        start('arm3', '清空购物清单')
        receipt, _ = wrong('mismatch', '确认清空记忆', 'memory_clear', clear, 120)
        self.assertIn('error', receipt)
        start('arm4', '清空购物清单')
        receipt, state = wrong('clear', '确认清空购物清单', 'family_list',
                               dict(group='shopping', operation='clear', confirmed=True), 180)
        self.assertTrue(receipt['ok'])
        self.assertEqual([], state['shopping'])
        self.assertEqual(seeded['memory'], state['memory'])

    def test_independent_providers_and_tool_loop(self):
        for protocol in ['openai_responses','openai_chat_completions']:
            for search in ['tavily','openai_responses']:
                with self.subTest(protocol=protocol,search=search):
                    c=config();c['llm']['protocol']=protocol;c['search']['protocol']=search
                    if search=='openai_responses':c['search'].pop('extract_url');c['search']['model']='fixture-search'
                    r=self.start(c);self.assertEqual(r['authorization'],'Bearer fake-reason-key');self.assertEqual(r['url'],c['llm']['url'])
                    tools=[tool(protocol,'family_list',dict(group='shopping',operation='add',entry='测试条目')),
                           tool(protocol,'web_search',dict(query='新闻'),call='search-one')]
                    result=self.complete(r,response(protocol,tools));request=result['requests'][0]
                    self.assertEqual(request['url'],c['search']['url']);self.assertEqual(request['authorization'],'Bearer fake-search-key')
                    self.assertEqual(request['scope'],r['scope']);self.assertNotEqual(request['token'],r['token'])
                    self.assertNotIn('fake-voice-key',json.dumps(request));self.assertNotIn('fake-reason-key',json.dumps(request))
                    self.assertEqual(json.loads(result['snapshot'])['shopping'],['测试条目'])
                    data=dict(results=[dict(title='新闻',url='https://source.fixture.test/news',content='报道')]) if search=='tavily' else dict(output=[dict(content=[dict(type='output_text',text='报道',annotations=[dict(type='url_citation',url='https://source.fixture.test/news',title='新闻')])])])
                    next_request=self.complete(request,data)['requests'][0];self.assertIn('source.fixture.test',next_request['body']);self.assertEqual(next_request['scope'],r['scope'])
                    final=self.complete(next_request,response(protocol));self.assertEqual(len(final['replies']),1);self.assertFalse(final['busy'])
    def test_cancellation_drops_late_write_and_reply(self):
        r=self.start();self.core.call('cancel');out=self.complete(r,response('openai_responses',[tool('openai_responses','memory_save',dict(value='不应写入'))]))
        self.assertEqual(json.loads(out['snapshot'])['memory'],[]);self.assertEqual(out['replies'],[])
    def test_new_task_supersedes_previous(self):
        old=self.start();new=self.core.call('start',id='new-task',history=history(),now=101)['requests'][0]
        self.assertNotEqual(old['scope'],new['scope'])
        self.assertFalse(self.complete(old,response('openai_responses'))['replies']);self.assertTrue(self.complete(new,response('openai_responses'))['replies'])
    def test_error_status_never_runs_pending_tools(self):
        for status in (0,401,429,500):
            r=self.start();out=self.complete(r,{'private':'not-for-output'},status)
            self.assertFalse(out['requests']);self.assertTrue(out['replies']);self.assertNotIn('not-for-output',str(out['replies']))
    def test_timeout_and_four_round_limit(self):
        r=self.start();out=self.core.call('tick',now=30100);self.assertTrue(out['replies']);self.assertFalse(self.complete(r,response('openai_responses'))['replies'])
        r=self.start()
        for i in range(4):
            out=self.complete(r,response('openai_responses',[tool('openai_responses','family_list',dict(group='shopping',operation='list'),call='list-'+str(i))]))
            if i<3:r=out['requests'][0]
        self.assertFalse(out['requests']);self.assertTrue(out['replies']);self.assertFalse(out['busy'])
    def test_search_disabled_does_not_request_search(self):
        c=config();c['search']=dict(enabled=False);r=self.start(c);self.assertNotIn('web_search',[t['name'] for t in json.loads(r['body'])['tools']])
        out=self.complete(r,response('openai_responses',[tool('openai_responses','web_search',dict(query='新闻'))]));self.assertEqual(out['requests'][0]['url'],c['llm']['url']);self.assertIn('search_unavailable',out['requests'][0]['body'])
    def test_unrequested_memory_write_is_denied(self):
        r=self.start()
        self.assertNotIn('memory_save',[t['name'] for t in json.loads(r['body'])['tools']])
        out=self.complete(r,response('openai_responses',[tool('openai_responses','memory_save',dict(value='test'))]))
        self.assertIn('permission_denied',out['requests'][0]['body'])
        self.assertEqual(json.loads(out['snapshot'])['memory'],[])
    def test_extract_is_capability_gated(self):
        r=self.start();out=self.complete(r,response('openai_responses',[tool('openai_responses','read_webpage',dict(url='https://public.fixture.test/page'))]));r=out['requests'][0]
        self.assertEqual(r['url'],config()['search']['extract_url']);out=self.complete(r,dict(results=[dict(url='https://public.fixture.test/page',raw_content='原文')]))
        self.assertIn('原文',out['requests'][0]['body'])
    def test_search_failure_returns_tool_error_then_reasoning(self):
        r=self.start();r=self.complete(r,response('openai_responses',[tool('openai_responses','web_search',dict(query='新闻'))]))['requests'][0]
        out=self.complete(r,{},429);self.assertIn('search_unavailable',out['requests'][0]['body'])
    def test_incomplete_or_oversized_response_cannot_write(self):
        r=self.start();out=self.complete(r,dict(status='incomplete',output=[tool('openai_responses','memory_save',dict(value='不保存'))]));self.assertFalse(json.loads(out['snapshot'])['memory'])
        r=self.start();out=self.core.call('complete',token=r['token'],status=200,body='x'*65537,now=101);self.assertTrue(out['replies']);self.assertFalse(out['requests'])
    def test_duplicate_call_and_restart_persistence(self):
        self.core.call('configure', config=config())
        def todo():
            return self.core.call('start', id='todo', now=100,
                                  history=[dict(role='user', content='把测试待办加入待办清单')])['requests'][0]
        r=todo();call=tool('openai_responses','family_list',dict(group='todo',operation='add',entry='测试待办'))
        out=self.complete(r,response('openai_responses',[call,call]));snapshot=out['snapshot'];self.assertEqual(json.loads(snapshot)['todo'],['测试待办'])
        self.assertTrue(self.core.call('snapshot_load',snapshot=snapshot)['loaded']);self.assertFalse(self.core.call('snapshot_load',snapshot=snapshot+'garbage')['loaded'])
        r=todo();out=self.complete(r,response('openai_responses',[call]));self.assertIn('already_applied',out['requests'][0]['body'])
    def test_live_client_delegation_uses_classified_context(self):
        self.core.call('configure',config=config());out=self.core.call('live_start',now=100)
        session=json.loads(out['send'][0])['session'];self.assertEqual(session['delegation']['type'],'client');self.assertEqual(session['model'],'fixture-live');self.assertNotIn('fixture-reason',str(session))
        self.core.call('receive',message=dict(type='session.started',session=dict(audio=dict(format=dict(type='audio/pcm',rate=16000)))),now=101)
        self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id='input',delta='查询购物清单'),now=110)
        out=self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='client-job',target='client')),now=111);self.assertFalse(out['requests'])
        out=self.core.call('receive',message=dict(type='decision.event',source_event_id='input',source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice='addressed')]))),now=112)
        r=out['requests'][0];self.assertIn('查询购物清单',r['body']);out=self.complete(r,response('openai_responses'),now=113)
        event=json.loads(out['send'][0]);self.assertEqual(event['type'],'session.commentary.append');self.assertEqual(event['delegation_id'],'client-job')
    def test_live_interrupt_invalidates_pending_mutation(self):
        self.core.call('configure',config=config());self.core.call('live_start',now=100)
        self.core.call('receive',message=dict(type='session.started',session=dict(audio=dict(format=dict(type='audio/pcm',rate=16000)))),now=101)
        def speech(event,text,choice,now):
            self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id=event,delta=text),now=now)
            return self.core.call('receive',message=dict(type='decision.event',source_event_id=event,source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice=choice)]))),now=now+1)
        speech('question','请记住测试内容','addressed',110)
        self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='cancelled',target='client')),now=112)
        r=self.core.call('tick',now=2700)['requests'][0]
        speech('stop','停一下','interrupt',2710)
        out=self.complete(r,response('openai_responses',[tool('openai_responses','memory_save',dict(value='测试内容'))]),now=2720)
        self.assertEqual(json.loads(out['snapshot'])['memory'],[]);self.assertFalse(out['replies']);self.assertFalse(out['requests'])
    def test_many_live_tasks_and_ignored_speech_do_not_replay_old_context(self):
        self.core.call('configure',config=config());self.core.call('live_start',now=100)
        self.core.call('receive',message=dict(type='session.started',session=dict(audio=dict(format=dict(type='audio/pcm',rate=16000)))),now=101)
        for i in range(40):
            now=200+i*50;event='q-'+str(i)
            self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id=event,delta='明确的查询'),now=now)
            self.core.call('receive',message=dict(type='decision.event',source_event_id=event,source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice='addressed')]))),now=now+1)
            out=self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='job-'+str(i),target='client')),now=now+2)
            self.assertEqual(len(out['requests']),1);self.complete(out['requests'][0],response('openai_responses'),now=now+3)
        self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id='tv',delta='电视对白'),now=2300)
        self.core.call('receive',message=dict(type='decision.event',source_event_id='tv',source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice='ignore')]))),now=2301)
        out=self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='ignored-tv',target='client')),now=2302)
        self.assertFalse(out['requests']);self.assertNotIn('电视对白',out['snapshot'])
    def test_farewell_cancels_pending_write_and_new_question_can_resume(self):
        self.core.call('configure',config=config());self.core.call('live_start',now=100)
        self.core.call('receive',message=dict(type='session.started',session=dict(audio=dict(format=dict(type='audio/pcm',rate=16000)))),now=101)
        def speech(event,text,choice,now):
            self.core.call('receive',message=dict(type='session.input_transcript.delta',event_id=event,delta=text),now=now)
            return self.core.call('receive',message=dict(type='decision.event',source_event_id=event,source_event_type='session.input_transcript.delta',event=dict(type='decision.completed',decision=dict(answers=[dict(name='interaction',choice=choice)]))),now=now+1)
        speech('first','保存测试内容','addressed',110)
        self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='before-bye',target='client')),now=112)
        r=self.core.call('tick',now=2700)['requests'][0]
        speech('bye','Pikoo 再见','farewell',2710)
        out=self.complete(r,response('openai_responses',[tool('openai_responses','memory_save',dict(value='测试内容'))]),now=2720)
        self.assertFalse(out['replies']);self.assertEqual(json.loads(out['snapshot'])['memory'],[])
        speech('again','还有一个问题','addressed',5300)
        out=self.core.call('receive',message=dict(type='session.delegation.created',delegation=dict(id='after-bye',target='client')),now=5302)
        self.assertEqual(len(out['requests']),1)
    def test_http_fragmentation_chunking_bounds_and_truncation(self):
        for wire in ['HTTP/1.1 200 OK\r\nContent-Length: 7\r\n\r\n{"x":1}', 'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\n{"x\r\n4\r\n":1}\r\n0\r\n\r\n']:
            self.core.call('http_begin')
            for i in range(0,len(wire),2):out=self.core.call('http_feed',data=wire[i:i+2])
            self.assertTrue(out['done']);self.assertTrue(out['ok']);self.assertEqual(out['body'],'{"x":1}')
        for wire in ['HTTP/1.1 200 OK\r\nContent-Length: 70000\r\n\r\n','HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n','HTTP/1.1 200 OK\r\nContent-Length: 7\r\n\r\n{']:
            self.core.call('http_begin');out=self.core.call('http_feed',data=wire,eof=True);self.assertFalse(out['ok'])
    def test_python_and_firmware_config_validation_agree(self):
        cases=[config(), {'version':1},
               {'version':1, 'plugins':{'volume':{'enabled':False},
                                        'sd':{'enabled':True}}},
               {'version':1, 'plugins':{'volume':{'enabled':1}}},
               {'version':1, 'plugins':{'Volume':{'enabled':True}}},
               {'version':1, 'plugins':{'volume':{'enabled':True,'gain_db':0}}}]
        for path,value in [('live.protocol','unknown'),('llm.url','http://not-tls.test'),('live.url','wss://key@host/path'),('llm.api_key','bad\r\nHeader:value'),('live.audio_rate',48000),('wifi.ssid','网'*11),('wifi.password','short'),('version',2),('search.protocol','unknown'),('search.extract_url','https://other.test/extract'),('network.proxy_url','https://proxy.test/path')]:
            c=config();keys=path.split('.');node=c
            for key in keys[:-1]:node=node.setdefault(key,{})
            node[keys[-1]]=value;cases.append(c)
        for c in cases:
            try:validate(c);valid=True
            except (ValueError,TypeError):valid=False
            self.assertEqual(self.core.call('validate',config=c)['valid'],valid)
    def test_http_reuse_requires_complete_framing_and_persistent_connection(self):
        for version,headers,reusable in [
            ('1.1','',True),('1.0','',False),
            ('1.0','Connection: Keep-Alive\r\n',True),
            ('1.1','Connection: keep-alive, CLOSE\r\n',False),
            ('1.1','Connection: close\r\nConnection: keep-alive\r\n',False)]:
            self.core.call('http_begin')
            out=self.core.call('http_feed',data=f'HTTP/{version} 200 OK\r\n{headers}Content-Length: 2\r\n\r\na')
            self.assertFalse(out['reusable'])
            out=self.core.call('http_feed',data='b')
            self.assertTrue(out['ok']);self.assertEqual(out['reusable'],reusable)
        self.core.call('http_begin')
        out=self.core.call('http_feed',data='HTTP/1.1 200 OK\r\n\r\nab',eof=True)
        self.assertTrue(out['done']);self.assertFalse(out['reusable'])
        self.core.call('http_begin')
        out=self.core.call('http_feed',data='HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\na\r\n0\r\n\r\n')
        self.assertTrue(out['done']);self.assertTrue(out['reusable'])

if __name__=='__main__':unittest.main()
