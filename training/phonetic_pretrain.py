# SPDX-License-Identifier: Apache-2.0
"""Transcript normalization and protected-source checks for CTC pretraining."""
import re


def phones(text):
    from pypinyin import pinyin,Style
    text=re.sub(r'pikoo|piku|pee[- ](?:koo|coo)','批枯',text,flags=re.I)
    if re.search('[A-Za-z0-9]',text):raise ValueError('Unnormalized transcript')
    text=''.join(re.findall('[\u4e00-\u9fff]',text))
    if not text:raise ValueError('Empty transcript')
    initial=pinyin(text,style=Style.INITIALS,strict=False,errors='ignore')
    final=pinyin(text,style=Style.FINALS,strict=False,errors='ignore')
    if len(initial)!=len(final):raise ValueError('Unaligned transcript')
    result=[]
    for i,f in zip(initial,final):
        if i[0]:result.append('i:'+i[0])
        if f[0]:result.append('f:'+f[0])
    return result


def eligible(row,protected):
    if row.get('evaluation_only') or row.get('frozen_holdout') or str(row.get('source','')).startswith('private-') or row.get('sha256') in protected:
        raise ValueError('Protected audio cannot enter acoustic pretraining')
    # A binary-negative prefix may inherit its parent's full transcript. That
    # label is valid for wake rejection, but not for phonetic alignment.
    if any(row.get(key) for key in ['mined_training_prefix','parent_sha256','causal_end_sample','augmentation']):return False
    return row['split']=='train' and row['source'] in {'ChildMandarin','PolyAI-MInDS14-zh-CN','Qwen3-TTS-synthetic-local','Google-Gemini-TTS-synthetic'}
