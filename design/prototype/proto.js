// Kleine Laufzeit für den Klick-Prototyp, ohne Abhängigkeiten.
// Vorlage in <template id="vorlage">, Logik in <script data-dc-script>.
// {{wert}} = Wert, <sc-for list as> = Schleife, <sc-if value> = Bedingung.
class DCLogic {
  state = {};
  setState(p) { const n = typeof p === 'function' ? p(this.state) : p; this.state = { ...this.state, ...n }; this._draw && this._draw(); }
  renderVals() { return {}; }
}
(() => {
  const HOLE = /\{\{\s*([\w$.]+)\s*\}\}/g, ONE = /^\{\{\s*([\w$.]+)\s*\}\}$/;
  const get = (v, p) => p.split('.').reduce((a, k) => (a == null ? a : a[k]), v);
  function build(node, v, out) {
    for (const n of node.childNodes) {
      if (n.nodeType === 3) { out.append(n.data.replace(HOLE, (_, p) => get(v, p) ?? '')); continue; }
      if (n.nodeType !== 1) continue;
      const tag = n.localName, val = (a) => get(v, (ONE.exec(n.getAttribute(a)) || [])[1] || '');
      if (tag === 'sc-for') { for (const x of val('list') || []) build(n, { ...v, [n.getAttribute('as')]: x }, out); continue; }
      if (tag === 'sc-if') { if (val('value')) build(n, v, out); continue; }
      const e = document.createElementNS(n.namespaceURI, tag);
      for (const a of n.attributes) {
        const m = ONE.exec(a.value);
        if (a.name.startsWith('on')) { if (m) e['_' + a.name] = get(v, m[1]); continue; }
        e.setAttribute(a.name, a.value.replace(HOLE, (_, p) => get(v, p) ?? ''));
      }
      build(n, v, e); out.append(e);
    }
  }
  function patch(old, neu) { // nur Unterschiede übernehmen, damit Regler beim Ziehen nicht springen
    const a = [...old.childNodes], b = [...neu.childNodes];
    b.forEach((n, i) => {
      const o = a[i];
      if (!o) return old.append(n);
      if (o.nodeType !== n.nodeType || o.localName !== n.localName) return o.replaceWith(n);
      if (o.nodeType === 3) { if (o.data !== n.data) o.data = n.data; return; }
      for (const t of [...o.attributes]) if (!n.hasAttribute(t.name)) o.removeAttribute(t.name);
      for (const t of n.attributes) if (o.getAttribute(t.name) !== t.value) o.setAttribute(t.name, t.value);
      if (o.localName === 'input') o.value = n.getAttribute('value');
      o._onclick = n._onclick; o._oninput = n._oninput;
      patch(o, n);
    });
    a.slice(b.length).forEach((n) => n.remove());
  }
  addEventListener('DOMContentLoaded', () => {
    const tpl = document.getElementById('vorlage').content;
    const C = new Function('DCLogic', document.querySelector('[data-dc-script]').textContent + ';return Component;')(DCLogic);
    const c = new C(), root = document.createElement('div');
    document.body.append(root);
    c._draw = () => { const f = document.createElement('div'); build(tpl, c.renderVals(), f); patch(root, f); };
    for (const t of ['click', 'input']) root.addEventListener(t, (ev) => {
      for (let e = ev.target; e && e !== root; e = e.parentNode) if (e['_on' + t]) { e['_on' + t](ev); break; }
    });
    c._draw(); c.componentDidMount && c.componentDidMount();
    window.__proto = c; document.documentElement.dataset.ready = '1';
  });
})();
