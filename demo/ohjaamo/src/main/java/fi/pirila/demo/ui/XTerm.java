package fi.pirila.demo.ui;

import com.vaadin.flow.component.Component;
import com.vaadin.flow.component.ComponentEvent;
import com.vaadin.flow.component.ComponentEventListener;
import com.vaadin.flow.component.DomEvent;
import com.vaadin.flow.component.EventData;
import com.vaadin.flow.component.Tag;
import com.vaadin.flow.component.dependency.CssImport;
import com.vaadin.flow.component.dependency.JsModule;
import com.vaadin.flow.component.dependency.NpmPackage;
import com.vaadin.flow.shared.Registration;

/**
 * xterm.js as a Vaadin component (frontend/tp-xterm.js). Unlike a line based
 * console it passes every key, including arrows, Esc and function keys, which
 * HkMaali's full-screen user interface needs.
 */
@Tag("tp-xterm")
@NpmPackage(value = "@xterm/xterm", version = "6.0.0")
@JsModule("./tp-xterm.js")
@CssImport("@xterm/xterm/css/xterm.css")
public class XTerm extends Component {

    public XTerm(int columns, int rows) {
        getElement().setAttribute("cols", Integer.toString(columns));
        getElement().setAttribute("rows", Integer.toString(rows));
    }

    public void write(String data) {
        getElement().callJsFunction("write", data);
    }

    public void reset() {
        getElement().callJsFunction("reset");
    }

    public void focusTerminal() {
        getElement().callJsFunction("focusTerminal");
    }

    public Registration addDataListener(ComponentEventListener<DataEvent> listener) {
        return addListener(DataEvent.class, listener);
    }

    /** Keys typed in the terminal, as the bytes a terminal would send. */
    @DomEvent("term-data")
    public static class DataEvent extends ComponentEvent<XTerm> {
        private final String data;

        public DataEvent(XTerm source, boolean fromClient, @EventData("event.detail.data") String data) {
            super(source, fromClient);
            this.data = data;
        }

        public String getData() {
            return data;
        }
    }
}
