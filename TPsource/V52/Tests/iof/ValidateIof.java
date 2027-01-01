///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 17+

// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Validates IOF XML 3.0 files against the IOF schema (REST API phase 4,
// batch 4: V-TLS-44, V-TST-4 c). Only the JDK is needed:
//
//   java Tests/iof/ValidateIof.java Tests/iof/*.xml      (from TPsource/V52)
//   jbang Tests/iof/ValidateIof.java Tests/iof/*.xml
//   ... --xsd IOF.xsd file.xml                           (a local copy of the schema)
//
// The schema is not stored in this repository: its repository gives no
// licence. It is downloaded from a fixed commit of
// github.com/international-orienteering-federation/datastandard-v3, its
// SHA-256 is checked, and it is kept in ~/.cache/tulospalvelu/.
// Exit code 0 when every file is valid, 1 when one is not, 2 on errors.

import java.io.IOException;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.security.MessageDigest;
import java.time.Duration;
import java.util.ArrayList;
import java.util.HexFormat;
import java.util.List;
import javax.xml.XMLConstants;
import javax.xml.transform.stream.StreamSource;
import javax.xml.validation.Schema;
import javax.xml.validation.SchemaFactory;
import javax.xml.validation.Validator;
import org.xml.sax.ErrorHandler;
import org.xml.sax.SAXException;
import org.xml.sax.SAXParseException;

public class ValidateIof {

    static final String COMMIT = "34c116ad1d17cffaf541197c261e535e499702db";
    static final String URL = "https://raw.githubusercontent.com/international-orienteering-federation/"
            + "datastandard-v3/" + COMMIT + "/IOF.xsd";
    static final String SHA256 = "9d00abaea14ba4bedfae910d68a01506c097a57c29b0492c49abb19034ae90a1";

    public static void main(String[] args) throws Exception {
        Path xsd = null;
        List<Path> files = new ArrayList<>();
        for (int i = 0; i < args.length; i++) {
            if (args[i].equals("--xsd") && i + 1 < args.length)
                xsd = Paths.get(args[++i]);
            else
                files.add(Paths.get(args[i]));
        }
        if (files.isEmpty()) {
            System.err.println("usage: ValidateIof [--xsd IOF.xsd] file.xml...");
            System.exit(2);
        }
        byte[] schemaBytes;
        try {
            schemaBytes = xsd != null ? Files.readAllBytes(xsd) : cachedSchema();
        } catch (IOException e) {
            System.err.println("schema not available: " + e.getMessage());
            System.exit(2);
            return;
        }
        String sha = sha256(schemaBytes);
        if (!sha.equals(SHA256)) {
            System.err.println("schema SHA-256 " + sha + " is not the IOF XML 3.0 schema of commit " + COMMIT);
            System.exit(2);
        }
        SchemaFactory sf = SchemaFactory.newInstance(XMLConstants.W3C_XML_SCHEMA_NS_URI);
        sf.setFeature(XMLConstants.FEATURE_SECURE_PROCESSING, true);
        Schema schema = sf.newSchema(new StreamSource(new java.io.ByteArrayInputStream(schemaBytes)));
        int bad = 0;
        for (Path f : files) {
            List<String> errors = new ArrayList<>();
            Validator v = schema.newValidator();
            v.setProperty(XMLConstants.ACCESS_EXTERNAL_DTD, "");
            v.setProperty(XMLConstants.ACCESS_EXTERNAL_SCHEMA, "");
            v.setErrorHandler(new ErrorHandler() {
                public void warning(SAXParseException e) { }
                public void error(SAXParseException e) { errors.add(line(e)); }
                public void fatalError(SAXParseException e) { errors.add(line(e)); }
            });
            try {
                v.validate(new StreamSource(f.toFile()));
            } catch (SAXException e) {
                if (errors.isEmpty())
                    errors.add(e.getMessage());
            }
            if (errors.isEmpty())
                System.out.println("valid    " + f);
            else {
                bad++;
                System.out.println("INVALID  " + f);
                for (String e : errors)
                    System.out.println("  " + e);
            }
        }
        System.exit(bad == 0 ? 0 : 1);
    }

    static String line(SAXParseException e) {
        return "line " + e.getLineNumber() + ": " + e.getMessage();
    }

    static String sha256(byte[] b) throws Exception {
        return HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(b));
    }

    // The schema from the cache, or downloaded (three tries) and cached.
    static byte[] cachedSchema() throws Exception {
        Path dir = Paths.get(System.getProperty("user.home"), ".cache", "tulospalvelu");
        Path file = dir.resolve("IOF-3.0-" + COMMIT.substring(0, 12) + ".xsd");
        if (Files.isRegularFile(file)) {
            byte[] b = Files.readAllBytes(file);
            if (sha256(b).equals(SHA256))
                return b;
        }
        HttpClient c = HttpClient.newBuilder().connectTimeout(Duration.ofSeconds(20))
                .followRedirects(HttpClient.Redirect.NORMAL).build();
        HttpRequest r = HttpRequest.newBuilder(URI.create(URL)).timeout(Duration.ofSeconds(60)).build();
        IOException last = null;
        for (int i = 0; i < 3; i++) {
            try {
                HttpResponse<byte[]> res = c.send(r, HttpResponse.BodyHandlers.ofByteArray());
                if (res.statusCode() != 200)
                    throw new IOException("HTTP " + res.statusCode() + " from " + URL);
                byte[] b = res.body();
                if (!sha256(b).equals(SHA256))
                    throw new IOException("downloaded schema has another SHA-256");
                Files.createDirectories(dir);
                Path tmp = Files.createTempFile(dir, "iof", ".tmp");
                Files.write(tmp, b);
                Files.move(tmp, file, java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                return b;
            } catch (IOException e) {
                last = e;
                Thread.sleep(2000);
            }
        }
        throw last;
    }
}
