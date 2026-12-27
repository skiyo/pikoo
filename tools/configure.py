#!/usr/bin/env python3
"""Validate or create a private, versioned Pikoo configuration. Never print secrets."""
import argparse
import getpass
import json
import os
import re
from pathlib import Path
from urllib.parse import urlsplit

LIMIT = 16384

# Basic settings are compiled separately from the text sent on every turn.
SETTINGS = {
    '名称': 'name', '读音': 'pronunciation', '英文读音': 'pronunciation_en',
    '语言': 'language', '时区': 'timezone', '国家': 'country', '城市': 'city',
}
SINGLE_LINE = {'pronunciation': 64, 'pronunciation_en': 64, 'country': 64, 'city': 96}

def endpoint(value, scheme):
    if not isinstance(value, str) or len(value)>2048 or any(ord(c)<=32 or ord(c)>=127 for c in value) or '\\' in value:
        raise ValueError('Invalid service URL')
    try:
        u=urlsplit(value)
        if u.scheme!=scheme or not u.hostname or u.username or u.password or u.fragment or (u.port is not None and not 1<=u.port<=65535):
            raise ValueError('Invalid service URL')
        host=u.hostname
        if ':' not in host and (len(host)>253 or host.startswith('.') or host.endswith('.') or any(not(c.isascii() and (c.isalnum() or c in '.-')) for c in host)):
            raise ValueError('Invalid service hostname')
    except (ValueError,UnicodeError):
        raise ValueError('Invalid service URL') from None
    return u

def agent_fields(path):
    """Compile only explicitly supplied private Markdown, never a repo AGENTS.md."""
    sections = {'基本设置': 'settings', 'settings': 'settings',
                '人格': 'role', 'personality': 'role', '交流习惯': 'role',
                'communication': 'role', '陪伴规则': 'role', 'rules': 'role',
                '家庭成员': 'profile', '家庭资料': 'profile', 'family': 'profile',
                'profile': 'profile', '个人资料': 'profile'}
    fields = {'role': [], 'profile': []}
    settings = {}
    group = None
    if path.stat().st_size > LIMIT:
        raise ValueError('Agent file is too large')
    for raw in path.read_text(encoding='utf-8-sig').splitlines():
        line = raw.strip()
        if not line or line.startswith('# '):
            continue
        if line.startswith('## '):
            group = sections.get(line[3:].strip().lower())
            if not group:
                raise ValueError('Unknown AGENT.md section')
        elif not group or line.startswith('#'):
            raise ValueError('Expected a supported level-two AGENT.md section')
        elif group == 'settings':
            key, sep, value = line.partition('=')
            key = key.strip().lower()
            key = SETTINGS.get(key, key)
            if not sep or key not in SETTINGS.values() or key in settings:
                raise ValueError('Expected a unique supported AGENT.md setting and =')
            settings[key] = value.strip()
        else:
            fields[group].append(line)
    if not any(fields.values()) and not any(settings.values()):
        raise ValueError('Empty AGENT.md')
    values = {k: v for k, v in settings.items() if v}
    if fields['role']:
        values['instructions'] = '\n'.join(fields['role'])
    if fields['profile']:
        values['profile'] = '\n'.join(fields['profile'])
    return values


def agent_patch(path):
    """A versionless envelope cannot replace credentials on older firmware."""
    fields = agent_fields(path)
    # Supply defaults only for local validation. Never fill missing wire fields.
    validate({'version': 1, 'agent': {'name': 'Pikoo', 'language': 'en', **fields}})
    return {'agent_patch': fields}


def search_patch(path):
    """Replace one complete provider block. Never merge an old key into a new endpoint."""
    def unique(pairs):
        if len(dict(pairs)) != len(pairs):
            raise ValueError('Duplicate search setting')
        return dict(pairs)
    search = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique)
    allowed = {'protocol', 'url', 'api_key', 'model', 'extract_url', 'enabled', 'direct'}
    if (not isinstance(search, dict) or not set(search) <= allowed or
            not search.get('url') or not search.get('api_key') or
            search.get('enabled', True) is not True):
        raise ValueError('Expected one complete, enabled search service with its own key')
    validate({'version': 1, 'search': search})
    return {'search_patch': search}


def with_agent_file(config, path, *, for_usb=False):
    if not path:
        return validate(config)
    if not isinstance(config, dict) or not isinstance(config.get('agent', {}), dict):
        raise ValueError('Invalid configuration section')
    agent = dict(config.get('agent', dict(name='Pikoo', language='en')))
    agent.update(agent_fields(path))
    result = validate(dict(config, agent=agent))
    if for_usb:
        # Wire-only hint. Missing private fields may exist solely on the board.
        result['_keep_agent_defaults'] = True
        if len(json.dumps(result, ensure_ascii=False, separators=(',', ':')).encode()) > LIMIT:
            raise ValueError('Configuration is too large')
    return result


def validate(c):
    if not isinstance(c,dict) or c.get('version')!=1 or isinstance(c.get('version'),bool):raise ValueError('Expected configuration version 1')
    if len(json.dumps(c,ensure_ascii=False,separators=(',',':')).encode())>LIMIT:raise ValueError('Configuration is too large')
    for section in ('wifi','agent','live','llm','search','network'):
        if section in c and not isinstance(c[section],dict):raise ValueError('Invalid configuration section')
        for key in ('ssid','password','name','language','instructions','protocol','url','api_key','model','voice','extract_url','proxy_url','proxy_basic'):
            if key in c.get(section,{}) and (not isinstance(c[section][key],str) or '\0' in c[section][key]):raise ValueError('Invalid configuration string')
    def bounded(value,maximum,required=True):
        return isinstance(value,str) and '\0' not in value and len(value.encode())<=maximum and (not required or bool(value))
    def secret(value):
        return isinstance(value,str) and (not value or len(value)<=1024 and all(32<ord(ch)<127 for ch in value))
    plugins = c.get('plugins', {})
    if not isinstance(plugins, dict) or len(plugins) > 16:
        raise ValueError('Invalid plugin settings')
    for plugin, settings in plugins.items():
        if (not re.fullmatch(r'[a-z][a-z0-9_-]{0,14}', plugin)
                or not isinstance(settings, dict)
                or set(settings) != {'enabled'}
                or type(settings['enabled']) is not bool):
            raise ValueError('Invalid plugin settings')
    if any(k in c for k in ('_wifi_slot','_keep_agent_defaults','agent_patch','search_patch')):
        raise ValueError('Reserved configuration key')
    if 'wifi' in c:
        wifi = c['wifi']
        profiles = wifi['networks'] if set(wifi) == {'networks'} else [wifi]
        if not isinstance(profiles, list) or len(profiles) > 10:
            raise ValueError('Expected at most 10 Wi-Fi networks')
        names = set()
        for profile in profiles:
            if (not isinstance(profile, dict) or set(profile) != {'ssid', 'password'}
                    or not bounded(profile['ssid'], 32)
                    or not bounded(profile['password'], 63, False)
                    or profile['password'] and len(profile['password'].encode()) < 8
                    or profile['ssid'] in names):
                raise ValueError('Invalid or duplicate Wi-Fi settings')
            names.add(profile['ssid'])
    agent=c.get('agent',dict(name='Pikoo',language='en',instructions=''))
    for key, limit in SINGLE_LINE.items():
        value = agent.get(key, '')
        if (not bounded(value, limit, False) or
                any(ord(ch) < 32 or ord(ch) == 127 for ch in value)):
            raise ValueError('Invalid agent ' + key)
    if not bounded(agent.get('profile',''),2048,False):
        raise ValueError('Invalid household profile')
    zone = agent.get('timezone','Asia/Shanghai')
    if not isinstance(zone,str) or not re.fullmatch(r'Asia/Shanghai|UTC(?:[+-](?:(?:0[0-9]|1[0-3]):[0-5][0-9]|14:00))?',zone):
        raise ValueError('Invalid timezone')
    cap = agent.get('max_volume_db',0)
    if type(cap) is not int or not -50 <= cap <= 0:
        raise ValueError('Invalid max_volume_db')
    if not bounded(agent.get('name'),64) or not bounded(agent.get('language'),32) or not bounded(agent.get('instructions',''),2048,False):raise ValueError('Invalid agent settings')
    for name,protocols,scheme in [('live',['openai_live'],'wss'),('llm',['openai_responses','openai_chat_completions'],'https')]:
        if name not in c:
            continue
        s=c.get(name,{})
        if s.get('protocol',protocols[0]) not in protocols:raise ValueError('Unsupported '+name+' protocol')
        endpoint(s.get('url'),scheme)
        if not secret(s.get('api_key','')) or not bounded(s.get('model'),128):raise ValueError('Invalid '+name+' settings')
    live=c.get('live',{})
    if type(live.get('audio_rate',16000)) is not int or live.get('audio_rate',16000) not in (16000,24000):raise ValueError('Invalid PCM rate')
    if not bounded(live.get('voice','marin'),64):raise ValueError('Invalid voice')
    search=c.get('search',{})
    if type(search.get('enabled',False)) is not bool:raise ValueError('Invalid search enabled flag')
    if type(search.get('direct',False)) is not bool:raise ValueError('Invalid search route')
    deepseek_url = 'https://api.deepseek.com/v1/tools/search'
    if search.get('direct') and (search.get('protocol') != 'deepseek' or search.get('url') != deepseek_url):
        raise ValueError('Direct proxy override requires the official DeepSeek search endpoint')
    if search.get('enabled','url' in search):
        protocol=search.get('protocol','openai_responses')
        if protocol not in ('openai_responses','tavily','deepseek'):raise ValueError('Unsupported search protocol')
        u=endpoint(search.get('url'),'https')
        if protocol == 'deepseek':
            key, llm = search.get('api_key'), c.get('llm', {})
            if (search.get('url') != deepseek_url or not key or key == live.get('api_key')
                    or (key == llm.get('api_key') and endpoint(llm['url'],'https').hostname != 'api.deepseek.com')):
                raise ValueError('Use the official DeepSeek search endpoint and a dedicated key')
        if not secret(search.get('api_key','')) or protocol=='openai_responses' and not bounded(search.get('model'),128):raise ValueError('Invalid search settings')
        if search.get('extract_url'):
            e=endpoint(search['extract_url'],'https')
            if protocol!='tavily' or (e.hostname,e.port or 443)!=(u.hostname,u.port or 443):raise ValueError('Extraction must use the search origin')
    network=c.get('network',{})
    if network.get('proxy_url'):
        p=endpoint(network['proxy_url'],'https')
        if p.path not in ('','/') or p.query:raise ValueError('Proxy URL must be an HTTPS origin')
    if not secret(network.get('proxy_basic','')) or network.get('proxy_basic') and not network.get('proxy_url'):raise ValueError('Invalid proxy settings')
    return c

def prompt_config(ui_language="en"):
    def tr(en,zh):return zh if ui_language=="zh-CN" else en
    c = dict(version=1)
    ssid = input(tr('2.4 GHz Wi-Fi SSID [blank for offline]: ',
                    '2.4 GHz 无线网络名称 [留空则离线]：')).strip()
    if ssid:
        c['wifi'] = dict(ssid=ssid, password=getpass.getpass(
            tr('Wi-Fi password: ', '无线网络密码：')))
    language = input(tr('Agent language [en; zh-CN for Chinese]: ',
                        'Agent 语言 [en；中文填 zh-CN]：')).strip() or 'en'
    c['agent'] = dict(name='Pikoo', language=language, instructions='')
    for role, label in (('live', 'Live'), ('llm', 'LLM'), ('search', 'Search')):
        url = input(tr(f'{label} endpoint [blank to skip]: ',
                       f'{label} 地址 [留空则跳过]：')).strip()
        if not url:
            continue
        c[role] = dict(url=url, model=input(tr(f'{label} model: ', f'{label} 模型：')).strip(),
                       api_key=getpass.getpass(tr(f'{label} API key: ', f'{label} 密钥：')))
    live = c.get('live', {})
    if (live.get('model') == 'gpt-live-1.2' and live.get('url') in (
            'wss://api.openai.com/v1/live/sessions', 'wss://api.openai.com/v1/live')):
        proxy = input(tr('HTTPS CONNECT proxy origin for Live video [blank for voice only]: ',
                         'Live 视频所用 HTTPS CONNECT 代理地址 [留空仅语音]：')).strip()
        if proxy:
            c['network'] = {'proxy_url': proxy}
            basic = getpass.getpass(tr('Proxy Basic credential (Base64, optional): ',
                                       '代理 Basic 凭据（Base64，可留空）：')).strip()
            if basic:
                c['network']['proxy_basic'] = basic
    validate(c)
    return c

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--language',choices=['en','zh-CN'],default='en');p.add_argument('--config',type=Path);p.add_argument('--init',type=Path);p.add_argument('--agent-file',type=Path);p.add_argument('--dry-run',action='store_true');a=p.parse_args();os.umask(0o077)
    if bool(a.config)==bool(a.init):p.error('choose --config to validate or --init to create a private configuration')
    if a.init:
        c=with_agent_file(prompt_config(a.language),a.agent_file);fd=os.open(a.init,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'w') as f:json.dump(c,f,ensure_ascii=False,indent=2);f.write('\n')
        print('Private configuration saved. No USB or provider calls were made.')
    else:
        with_agent_file(json.loads(a.config.read_text()),a.agent_file);print('Configuration is valid. No values displayed; no USB or provider calls were made.')
if __name__=='__main__':
    try:main()
    except (ValueError,OSError,TypeError) as e:raise SystemExit(str(e))
