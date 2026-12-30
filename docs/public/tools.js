async function postJson(url, body) {
  const r = await fetch(url, {method: 'POST', headers: {'content-type': 'application/json'}, body: JSON.stringify(body)});
  const data = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(data.error || ('HTTP ' + r.status));
  return data;
}
const $ = (id) => document.getElementById(id);
$('btn-encrypt').onclick = async () => {
  $('enc-out').textContent = 'Encrypting…';
  try { const d = await postJson('/api/tools/encrypt', {text: $('enc-text').value, password: $('enc-pass').value, mode: $('enc-mode').value}); $('enc-out').textContent = d.ciphertext; }
  catch (e) { $('enc-out').textContent = 'Error: ' + e.message; }
};
$('btn-decrypt').onclick = async () => {
  $('enc-out').textContent = 'Decrypting…';
  try { const d = await postJson('/api/tools/decrypt', {ciphertext: $('enc-text').value, password: $('enc-pass').value, mode: $('enc-mode').value}); $('enc-out').textContent = d.text; }
  catch (e) { $('enc-out').textContent = 'Error: ' + e.message; }
};
$('btn-hash').onclick = async () => {
  try { const d = await postJson('/api/tools/hash', {text: $('hash-text').value, key: $('hash-key').value});
    $('hash-out').textContent = 'BLAKE3: ' + d.blake3 + '\nSHA-256: ' + d.sha256 + (d.hmac_sha256 ? '\nHMAC-SHA256: ' + d.hmac_sha256 : ''); }
  catch (e) { $('hash-out').textContent = 'Error: ' + e.message; }
};
$('btn-password').onclick = async () => {
  const r = await fetch('/api/tools/password?length=' + encodeURIComponent($('pw-length').value));
  const d = await r.json(); $('pw-out').textContent = d.password;
};
$('btn-password-copy').onclick = () => navigator.clipboard.writeText($('pw-out').textContent);
$('btn-encode').onclick = async () => {
  try { const d = await postJson('/api/tools/encode', {text: $('enc2-text').value, mode: $('enc2-mode').value}); $('enc2-out').textContent = d.result; }
  catch (e) { $('enc2-out').textContent = 'Error: ' + e.message; }
};
function showSnippet() {
  const el = document.getElementById('snippet-' + $('snippet-lang').value);
  $('snippet-out').textContent = el ? el.textContent.trim() : '';
}
$('snippet-lang').onchange = showSnippet;
$('btn-snippet-copy').onclick = () => navigator.clipboard.writeText($('snippet-out').textContent);
$('btn-enc-copy').onclick = () => navigator.clipboard.writeText($('enc-out').textContent);
$('btn-enc-use').onclick = () => { $('enc-text').value = $('enc-out').textContent; };
showSnippet();
