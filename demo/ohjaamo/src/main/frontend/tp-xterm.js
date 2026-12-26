// A terminal for one HkMaali screen: xterm.js in the browser, the program on a
// pseudo terminal in the server (Station.java). Keys go to the server as
// "term-data" events; the server writes the program's output with write().
import { Terminal } from '@xterm/xterm';

// A terminal is grey unless typing goes to it: the viewer has the turn (the
// server sets "turn") and the terminal has the keyboard focus ("focused").
const style = document.createElement('style');
style.textContent = `
  tp-xterm { display: block; transition: filter 0.2s, opacity 0.2s; }
  tp-xterm:not([turn][focused]) { filter: grayscale(1); opacity: 0.55; }
`;
document.head.appendChild(style);

class TpXterm extends HTMLElement {
  connectedCallback() {
    if (this.term) {
      return;
    }
    this.term = new Terminal({
      cols: Number(this.getAttribute('cols') || 80),
      rows: Number(this.getAttribute('rows') || 50),
      fontSize: this.fittingFontSize(),
      fontFamily: 'ui-monospace, "DejaVu Sans Mono", Menlo, Consolas, monospace',
      cursorBlink: true,
      scrollback: 0,
      allowProposedApi: false,
    });
    this.term.open(this);
    this.term.textarea.addEventListener('focus', () => this.setAttribute('focused', ''));
    this.term.textarea.addEventListener('blur', () => this.removeAttribute('focused'));
    this.onResize = () => {
      const size = this.fittingFontSize();
      if (size !== this.term.options.fontSize) {
        this.term.options.fontSize = size;
      }
    };
    window.addEventListener('resize', this.onResize);
    this.term.onData((data) => {
      this.dispatchEvent(new CustomEvent('term-data', { detail: { data } }));
    });
    if (this.pending) {
      this.term.write(this.pending);
      this.pending = null;
    }
  }

  disconnectedCallback() {
    if (this.onResize) {
      window.removeEventListener('resize', this.onResize);
    }
  }

  // A font size that fits two terminals side by side and all rows on the
  // screen (a monospace character is about 0.6 em wide, a row 1.17 em high).
  fittingFontSize() {
    const cols = Number(this.getAttribute('cols') || 80);
    const rows = Number(this.getAttribute('rows') || 50);
    const perTerminal = window.innerWidth / 2 - 32;
    const height = window.innerHeight - 150;
    const size = Math.min(perTerminal / (cols * 0.6), height / (rows * 1.17));
    return Math.max(8, Math.min(16, Math.floor(size * 2) / 2));
  }

  write(data) {
    if (this.term) {
      this.term.write(data);
    } else {
      this.pending = (this.pending || '') + data;
    }
  }

  reset() {
    this.pending = null;
    if (this.term) {
      this.term.reset();
    }
  }

  focusTerminal() {
    if (this.term) {
      this.term.focus();
    }
  }
}

customElements.define('tp-xterm', TpXterm);
