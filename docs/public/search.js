// Progressive enhancement only: search works without JavaScript via /search?q=.
document.addEventListener('keydown', (event) => {
  const input = document.querySelector('.searchbox input');
  if (!input) return;
  if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'k') {
    event.preventDefault();
    input.focus();
    input.select();
  }
  if (event.key === '/' && !/INPUT|TEXTAREA/.test(document.activeElement.tagName)) {
    event.preventDefault();
    input.focus();
  }
});
