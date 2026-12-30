// Decrypts the docs main content in the browser.
// This is view-source obfuscation, NOT security: the AES-256-GCM key is
// BLAKE3("vena-docs-source-v1") and its hex is embedded below, so anyone
// can decrypt. Head metadata, nav, and the plaintext summary are sent
// unencrypted for SEO/no-JS; every visitor gets the same response.
(async () => {
  const payloadEl = document.getElementById('vena-payload');
  const mainEl = document.getElementById('vena-main');
  if (!payloadEl || !mainEl || !window.crypto || !crypto.subtle) return;
  try {
    const keyHex = '9933024e9d3c992abd14b9d3da7078b76d2f626853962b41d7eecc81f17fec8c';
    const keyBytes = new Uint8Array(keyHex.match(/../g).map((h) => parseInt(h, 16)));
    const key = await crypto.subtle.importKey('raw', keyBytes, 'AES-GCM', false, ['decrypt']);
    const raw = Uint8Array.from(atob(payloadEl.textContent.trim()), (c) => c.charCodeAt(0));
    const nonce = raw.slice(0, 12);
    const sealed = raw.slice(12);
    const plain = await crypto.subtle.decrypt(
      { name: 'AES-GCM', iv: nonce, additionalData: new TextEncoder().encode('vena-docs-source-v1') },
      key,
      sealed
    );
    mainEl.innerHTML = new TextDecoder().decode(plain);
    mainEl.hidden = false;
    const summary = document.querySelector('.seo-summary');
    if (summary) summary.remove();
    payloadEl.remove();
  } catch (e) {
    // Leave the plaintext summary visible if decryption fails.
  }
})();
