package fi.pirila.tulospalvelu.relay;

import org.w3c.dom.Document;
import org.w3c.dom.Element;
import org.w3c.dom.Node;
import org.w3c.dom.NodeList;

import javax.xml.parsers.DocumentBuilderFactory;
import java.io.IOException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * A class of a relay competition, from KilpSrj.xml as ViestiWin writes it
 * (Juk/VXml.cpp kirjXmlClasses): {@code Classes/Class[@ClassNo]} with
 * {@code ClassId}, {@code StartTime}, {@code LegCount} and {@code Legs/Leg}.
 *
 * @param index     index in KILP.DAT (ClassNo - 1)
 * @param id        class id, e.g. "H21"
 * @param legs      number of legs of this class
 * @param startTime class start as "hh:mm:ss", empty if none
 * @param distances leg lengths as written ("5,7"), one per leg
 * @param intermediaries intermediate time points of each leg, one list per leg
 */
public record RelayClass(int index, String id, int legs, String startTime, List<String> distances,
                         List<List<Intermediary>> intermediaries) {

    /** An intermediate time point of a leg: order 1.., control code, distance as written. */
    public record Intermediary(int order, int code, String distance, boolean isPublic) {
    }

    /**
     * Event code, name and date (Event/EventData of KilpSrj.xml). The name is
     * Name, or the Title the individual-competition programs write.
     */
    public record EventData(String code, String name, String date) {
    }

    public static EventData readEvent(Path kilpSrj) throws IOException {
        Element data = child(parse(kilpSrj).getDocumentElement(), "EventData");
        if (data == null) {
            return new EventData("", "", "");
        }
        String name = text(data, "Name");
        return new EventData(text(data, "EventCode"), name.isBlank() ? text(data, "Title") : name,
                text(data, "Date"));
    }

    private static Document parse(Path kilpSrj) throws IOException {
        try {
            DocumentBuilderFactory f = DocumentBuilderFactory.newInstance();
            f.setFeature("http://apache.org/xml/features/disallow-doctype-decl", true);
            return f.newDocumentBuilder().parse(kilpSrj.toFile());
        } catch (Exception e) {
            throw new IOException("Cannot read " + kilpSrj + ": " + e.getMessage(), e);
        }
    }

    public static List<RelayClass> read(Path kilpSrj) throws IOException {
        Document doc = parse(kilpSrj);
        List<RelayClass> classes = new ArrayList<>();
        NodeList list = doc.getElementsByTagName("Class");
        for (int i = 0; i < list.getLength(); i++) {
            Element c = (Element) list.item(i);
            String no = c.getAttribute("ClassNo");
            if (no.isEmpty()) {
                continue;
            }
            List<String> distances = new ArrayList<>();
            List<List<Intermediary>> points = new ArrayList<>();
            Element legs = child(c, "Legs");
            if (legs != null) {
                for (Node n = legs.getFirstChild(); n != null; n = n.getNextSibling()) {
                    if (n instanceof Element leg && leg.getTagName().equals("Leg")) {
                        Element d = child(leg, "Distance");
                        distances.add(d == null ? "" : text(d, "Value"));
                        List<Intermediary> legPoints = new ArrayList<>();
                        Element inter = child(leg, "Intermediaries");
                        if (inter != null) {
                            for (Node m = inter.getFirstChild(); m != null; m = m.getNextSibling()) {
                                if (m instanceof Element p && p.getTagName().equals("Intermediary")) {
                                    String id = text(p, "Id");
                                    String pub = text(p, "Public");
                                    legPoints.add(new Intermediary(Integer.parseInt(p.getAttribute("Order")),
                                            id.isEmpty() ? 0 : Integer.parseInt(id), text(p, "Distance"),
                                            !pub.equalsIgnoreCase("No")));
                                }
                            }
                        }
                        points.add(List.copyOf(legPoints));
                    }
                }
            }
            String count = text(c, "LegCount");
            classes.add(new RelayClass(Integer.parseInt(no) - 1, text(c, "ClassId"),
                    count.isEmpty() ? distances.size() : Integer.parseInt(count),
                    text(c, "StartTime"), List.copyOf(distances), List.copyOf(points)));
        }
        return classes;
    }

    private static Element child(Element parent, String tag) {
        for (Node n = parent.getFirstChild(); n != null; n = n.getNextSibling()) {
            if (n instanceof Element e && e.getTagName().equals(tag)) {
                return e;
            }
        }
        return null;
    }

    private static String text(Element parent, String tag) {
        Element e = child(parent, tag);
        return e == null ? "" : e.getTextContent().trim();
    }
}
