// SPDX-License-Identifier: Apache-2.0
// Execute the embedded page with an isolated DOM, clock and fetch stub.
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {readFileSync} = require('node:fs');
const {join} = require('node:path');
const vm = require('node:vm');
const html = readFileSync(join(__dirname, '../plugins/wifi/portal_page.hpp'), 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];
class Element {
  value = '';
  children = [];
  append(...parts) { this.children.push(...parts); }
  replaceChildren() { this.children = []; }
  focus() {}
}
test('phone setup lists names as text and posts only explicit changes', async () => {
  const elements = new Map([...html.matchAll(/ id="(\w+)"/g)].map(m => [m[1], new Element()]));
  const get = id => elements.get(id);
  const posts = [];
  const state = {token:'one-use', status:'idle', saved:['Library'],
    nearby:[{ssid:'<img>&+ 树', secured:true, rssi:-45}]};
  let confirm = false, alert = 0, timer;
  vm.runInNewContext(script, {
    document: {getElementById:get, createElement:()=>new Element(), querySelectorAll:()=>[]},
    TextEncoder, confirm:()=>confirm, alert:()=>alert++,
    setTimeout:f=>{timer=f;},
    fetch:async (url, opts) => {
      if(url==='/state')return {ok:true, text:async()=>JSON.stringify(state)};
      assert.equal(url,'/action');
      assert.equal(opts.method,'POST');
      assert.equal(opts.headers['X-Pikoo'],state.token);
      posts.push(opts.body);
      return {ok:true};
    }
  });
  const settle = () => new Promise(resolve=>setImmediate(resolve));
  await settle();
  const choose = get('nearby').children[0].children[0];
  assert.equal(choose.textContent,state.nearby[0].ssid);
  choose.onclick();
  assert.equal(get('replacement').hidden,true);
  state.saved.push('A','B','C','D','E','F','G','H','Old <name>');
  await timer();
  assert.equal(get('replacement').hidden,false);
  assert.match(get('replacement').textContent,/Old <name>/);
  get('ssid').value='Library';
  get('ssid').oninput();
  assert.equal(get('replacement').hidden,true);
  get('nearby').children[0].children[0].onclick();
  assert.equal(get('replacement').hidden,false);
  get('join').onclick();
  assert.equal(alert,1);
  assert.deepEqual(posts,[]);
  get('pwd').value = 'fixture +%密码';
  get('join').onclick();
  get('join').onclick();
  await settle();
  assert.deepEqual(posts,['join\n<img>&+ 树\nfixture +%密码']);
  assert.equal(get('pwd').value,'');
  state.status='testing';await timer();
  get('scan').onclick();await settle();
  assert.equal(posts.length,1);
  state.status='failed';await timer();
  assert.match(get('status').textContent,/失败/);
  const forget = get('saved').children[0].children[1];
  forget.onclick();await settle();
  assert.equal(posts.length,1);
  confirm=true;forget.onclick();await settle();
  assert.equal(posts[1],'forget\nLibrary');
  get('exit').onclick();await settle();
  assert.equal(posts[2],'exit');
});
