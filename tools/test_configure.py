import copy,json,unittest
from pathlib import Path
from configure import validate
from configure import prompt_config
from unittest.mock import patch
class ConfigTest(unittest.TestCase):
 def test_private_agent_file(self):
  from configure import with_agent_file
  import tempfile
  with tempfile.TemporaryDirectory() as folder:
   f=Path(folder)/'AGENT.md'
   f.write_text('# Pikoo\n## 人格\n友善\n## 家庭成员\n- 小雨\n## 陪伴规则\n不要猜测')
   original=copy.deepcopy(self.c)
   c=with_agent_file(self.c,f)
   self.assertEqual(c['agent']['profile'],'- 小雨')
   self.assertEqual(c['agent']['instructions'],'友善\n不要猜测')
   self.assertEqual(self.c,original)
   for invalid in ('## Unknown\nhello','## Family\n'+'猫'*700,'No heading'):
    f.write_text(invalid)
    with self.assertRaises(ValueError):with_agent_file(self.c,f)
 def test_prompt_language_does_not_override_agent_language(self):
  for language in ('en','zh-CN'):
   with patch('builtins.input',side_effect=['fixture-wifi','','wss://voice.fixture.test/v1/live/sessions','fixture-live','https://llm.fixture.test/v1/responses','fixture-reason','https://search.fixture.test/v1/responses','fixture-search']) as ask,patch('getpass.getpass',side_effect=['fixture-password','fake-live-key','fake-llm-key','fake-search-key']):
    value=prompt_config(language)
   self.assertEqual(value['agent']['language'],'en');validate(value)
   for service in ('live','llm','search'):
    self.assertEqual(set(value[service]),{'url','model','api_key'})
   self.assertIn('无线' if language=='zh-CN' else 'Wi-Fi',ask.call_args_list[0].args[0])
 def setUp(self):self.c=json.loads((Path(__file__).resolve().parents[1]/'examples/device.example.json').read_text())
 def test_valid(self):self.assertEqual(validate(self.c),self.c)
 def test_independent_keys_and_urls(self):
  self.c['llm'].update(protocol='openai_chat_completions',url='https://another.example:9443/custom',api_key='different-key');validate(self.c)
 def test_unknown_protocol(self):
  self.c['llm']['protocol']='guess'
  with self.assertRaises(ValueError):validate(self.c)
 def test_network_list(self):
  profiles = [dict(ssid='网'+str(i), password='') for i in range(10)]
  self.c['wifi'] = dict(networks=profiles)
  validate(self.c)
  validate(dict(version=1, wifi=dict(networks=[])))
  for value in (None, {}, profiles+[profiles[0]], profiles[:1]*2,
                [dict(ssid='x',password='bad')], [dict(ssid='x')],
                [dict(ssid='a'*33,password='')], [dict(ssid='wifi',password='a'*64)]):
   with self.assertRaises(ValueError):validate(dict(version=1,wifi=dict(networks=value)))
  with self.assertRaises(ValueError):validate(dict(version=1,_wifi_slot=0))
 def test_utf8_limit(self):
  self.c['wifi']['ssid']='网'*11
  with self.assertRaises(ValueError):validate(self.c)
 def test_url_credential(self):
  self.c['live']['url']='wss://secret@host/path'
  with self.assertRaises(ValueError):validate(self.c)
 def test_key_injection(self):
  self.c['llm']['api_key']='bad\r\nHeader:value'
  with self.assertRaises(ValueError):validate(self.c)
 def test_optional_config(self):
  self.assertEqual(validate({'version':1}),{'version':1})
  del self.c['wifi'],self.c['search']
  validate(self.c)
 def test_present_search_uses_responses_without_enabled_flag(self):
  del self.c['search']['model']
  with self.assertRaisesRegex(ValueError,'Invalid search settings'):validate(self.c)
  self.c['search']={'enabled':False}
  validate(self.c)
 def test_plugin_startup_settings(self):
  self.c['plugins']={'volume':{'enabled':False},'sd':{'enabled':True}}
  validate(self.c)
  for plugins in ({'Volume':{'enabled':True}}, {'volume':{'enabled':1}},
                  {'volume':{'enabled':True,'gain_db':0}}, ['volume']):
   self.c['plugins']=plugins
   with self.assertRaisesRegex(ValueError,'Invalid plugin settings'):validate(self.c)
 def test_extract_origin(self):
  self.c['search']=dict(enabled=True,protocol='tavily',url='https://search.example/search',extract_url='https://other.example/extract',api_key='fake')
  with self.assertRaises(ValueError):validate(self.c)
