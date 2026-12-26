package in.virit.pirila.live;

/**
 * Turns competition identifiers into MQTT topic levels.
 *
 * <p>Class ids and event codes come from KilpSrj.xml and are free text —
 * "H21 A", "D-21", "KOODI/2". Anything containing {@code / + #} would silently
 * change the topic shape or collide with a wildcard, so identifiers are
 * normalised once, here, and the same normalised value is what the API
 * publishes in payloads. A client can therefore always build a topic from a
 * payload field without knowing these rules.
 */
public final class Topics {

    private Topics() {}

    /**
     * Keep letters, digits, '-' and '_'; fold everything else (including the
     * MQTT-significant {@code / + #} and whitespace) to '_'. Finnish letters
     * are transliterated rather than dropped so "MÄ" and "MA" stay distinct
     * from each other only where they genuinely differ.
     */
    public static String sanitize(String raw, String fallback) {
        if (raw == null || raw.isBlank()) return fallback;
        StringBuilder sb = new StringBuilder(raw.length());
        for (char c : raw.trim().toCharArray()) {
            char m = switch (c) {
                case 'ä', 'Ä' -> 'a';
                case 'ö', 'Ö' -> 'o';
                case 'å', 'Å' -> 'a';
                default -> c;
            };
            if (Character.isLetterOrDigit(m) && m < 128) {
                sb.append(m);
            } else if (m == '-' || m == '_') {
                sb.append(m);
            } else {
                sb.append('_');
            }
        }
        String s = sb.toString();
        return s.isBlank() || s.chars().allMatch(c -> c == '_') ? fallback : s;
    }
}
