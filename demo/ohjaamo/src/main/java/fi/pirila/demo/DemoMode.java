package fi.pirila.demo;

/** The competition the demo runs: an individual one or a relay. */
public enum DemoMode {

    INDIVIDUAL("Henkilökohtainen: kevät 2025 (1 493 kilpailijaa)", "kevat2025", "HkMaali",
            new String[]{"KILP.DAT", "KilpSrj.xml", "radat1.xml"}),
    RELAY("Viesti: SM-viesti 2026 (653 joukkuetta, 3 osuutta)", "smviesti2026", "JukMaali",
            new String[]{"KILP.DAT", "KilpSrj.xml"});

    private final String label;
    private final String dataName;
    private final String executable;
    private final String[] files;

    DemoMode(String label, String dataName, String executable, String[] files) {
        this.label = label;
        this.dataName = dataName;
        this.executable = executable;
        this.files = files;
    }

    public String label() {
        return label;
    }

    /** Directory under {@code demo.home}/data. */
    public String dataName() {
        return dataName;
    }

    /** Program under {@code demo.home}: HkMaali, or ViestiMaali (JukMaali) for a relay. */
    public String executable() {
        return executable;
    }

    public String[] files() {
        return files;
    }
}
