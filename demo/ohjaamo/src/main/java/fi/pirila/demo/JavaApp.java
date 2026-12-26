package fi.pirila.demo;

import java.io.IOException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.TimeUnit;

/** A Java program of the demo (webadmin, live-mqtt) run as its own process. */
class JavaApp {

    private final String name;
    private final Path jar;
    private final Path directory;
    private final String maxHeap;
    private volatile Process process;

    JavaApp(String name, Path jar, Path directory, String maxHeap) {
        this.name = name;
        this.jar = jar;
        this.directory = directory;
        this.maxHeap = maxHeap;
    }

    String getName() {
        return name;
    }

    Path getDirectory() {
        return directory;
    }

    boolean isAlive() {
        Process p = process;
        return p != null && p.isAlive();
    }

    synchronized void start(List<String> args) throws IOException {
        if (isAlive()) {
            return;
        }
        List<String> cmd = new ArrayList<>(List.of(
                Path.of(System.getProperty("java.home"), "bin", "java").toString(),
                "-Xmx" + maxHeap, "-jar", jar.toString()));
        cmd.addAll(args);
        process = new ProcessBuilder(cmd)
                .directory(directory.toFile())
                .redirectErrorStream(true)
                .redirectOutput(directory.resolve(name + "-console.log").toFile())
                .start();
    }

    synchronized void stop() {
        Process p = process;
        process = null;
        if (p == null) {
            return;
        }
        p.destroy();
        try {
            if (!p.waitFor(15, TimeUnit.SECONDS)) {
                p.destroyForcibly();
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }
}
