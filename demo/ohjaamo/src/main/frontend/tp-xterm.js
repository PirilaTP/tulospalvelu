// A terminal for one HkMaali screen: xterm.js in the browser, the program on a
// pseudo terminal in the server (Station.java). Keys go to the server as
// "term-data" events; the server writes the program's output with write().
import { Terminal } from '@xterm/xterm';

class TpXterm extends HTMLElement {
  connectedCallback() {
    if (this.term) {
      return;
    }
    this.term = new Terminal({
      cols: Number(this.getAttribute('cols') || 80),
      rows: Number(this.getAttribute('rows') || 50),
      fontSize: 13,
      fontFamily: 'ui-monospace, "DejaVu Sans Mono", Menlo, Consolas, monospace',
      cursorBlink: true,
      scrollback: 0,
      allowProposedApi: false,
    });
    this.term.open(this);
    this.term.onData((data) => {
      this.dispatchEvent(new CustomEvent('term-data', { detail: { data } }));
    });
    if (this.pending) {
      this.term.write(this.pending);
      this.pending = null;
    }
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
