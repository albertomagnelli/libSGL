package de.sgl.editor.qa;

import de.sgl.editor.cdi.CdiContext;
import de.sgl.editor.model.TileSet;
import de.sgl.editor.service.ProjectService;
import de.sgl.editor.ui.FxLoader;
import de.sgl.editor.ui.docking.DockManager;
import de.sgl.editor.ui.docking.PanelFactory;
import de.sgl.editor.ui.docking.PanelId;

import jakarta.enterprise.inject.se.SeContainer;
import jakarta.enterprise.inject.se.SeContainerInitializer;

import javafx.animation.PauseTransition;
import javafx.application.Application;
import javafx.application.Platform;
import javafx.embed.swing.SwingFXUtils;
import javafx.scene.Node;
import javafx.scene.Scene;
import javafx.scene.control.ComboBox;
import javafx.scene.image.WritableImage;
import javafx.stage.Stage;
import javafx.util.Duration;

import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.stream.Stream;

/**
 * QA-Demo für den Tileset-Import: legt ein Frischprojekt an, öffnet das Panel
 * „Kachelpalette“, importiert ein generiertes Tileset-Bild über
 * ProjectService.importTileset (derselbe Aufruf, den der Dateidialog auslöst)
 * und prüft, ob die Palette den Tileset anschließend anzeigt.
 * Vorher/Nachher-Screenshots landen im Zielverzeichnis.
 *
 * Aufruf: java de.sgl.editor.qa.TilesetImportDemo &lt;zielverzeichnis&gt;
 * Exit-Code 0 = Palette aktualisiert, 1 = Palette bleibt leer (Bug).
 */
public final class TilesetImportDemo extends Application {
    private SeContainer container;
    private int exitCode = 1;

    public static void main(String[] args) {
        launch(args);
    }

    @Override
    public void init() {
        container = SeContainerInitializer.newInstance().initialize();
        container.select(CdiContext.class).get().set(container);
    }

    @Override
    public void start(Stage stage) throws Exception {
        final Path work = Path.of(getParameters().getRaw().isEmpty()
                ? "/tmp/opencode/leveleditor-qa" : getParameters().getRaw().get(0)).toAbsolutePath();
        final FxLoader loader = container.select(FxLoader.class).get();
        final FxLoader.View<?> view = loader.load("/fxml/MainWindow.fxml");
        final Scene scene = new Scene(view.root(), 1280, 800);
        scene.getStylesheets().add(getClass().getResource("/css/editor.css").toExternalForm());
        stage.setTitle("sgl Leveleditor – QA-Demo Tileset-Import");
        stage.setScene(scene);
        stage.show();

        final ProjectService projects = container.select(ProjectService.class).get();
        final DockManager docks = container.select(DockManager.class).get();
        final PanelFactory factory = container.select(PanelFactory.class).get();

        Platform.runLater(() -> {
            try {
                deleteRecursively(work);
                projects.newProject(work, "QaProjekt");
                docks.activate(PanelId.PALETTE);
                final Path image = createTilesetImage(work.resolve("QaProjekt/assets/neuer_tileset.png"));
                System.out.println("[QA] Projekt angelegt: " + work.resolve("QaProjekt"));
                System.out.println("[QA] Tileset-Bild: " + image);
                System.out.println("[QA] Palette vor dem Import: " + paletteItems(factory));
                snapshot(stage, work.resolve("palette-vorher.png"));

                projects.importTileset(image);

                final PauseTransition pause = new PauseTransition(Duration.millis(600));
                pause.setOnFinished(event -> {
                    final String after = paletteItems(factory);
                    System.out.println("[QA] Palette nach dem Import: " + after);
                    System.out.println("[QA] " + paletteCanvasInfo(factory, work));
                    final StringBuilder sceneCanvases = new StringBuilder();
                    collectCanvases(stage.getScene().getRoot(), sceneCanvases, work);
                    System.out.println("[QA] Szene: " + sceneCanvases);
                    snapshot(stage, work.resolve("palette-nachher.png"));
                    if (after.contains("neuer_tileset")) {
                        System.out.println("[QA] OK: Die Kachelpalette zeigt den importierten Tileset an.");
                        exitCode = 0;
                    } else {
                        System.out.println("[QA] FEHLER: Die Kachelpalette wurde nach dem Import NICHT aktualisiert.");
                    }
                    final PauseTransition second = new PauseTransition(Duration.millis(1200));
                    second.setOnFinished(finished -> {
                        stage.toFront();
                        System.out.println("[QA] Fenster bei " + (int) stage.getX() + "," + (int) stage.getY()
                                + " Größe " + (int) stage.getWidth() + "x" + (int) stage.getHeight());
                        try {
                            javafx.scene.image.WritableImage panel = factory.handle(PanelId.PALETTE).content()
                                    .snapshot(null, null);
                            javax.imageio.ImageIO.write(javafx.embed.swing.SwingFXUtils.fromFXImage(panel, null),
                                    "png", work.resolve("palette-panel-node.png").toFile());
                            System.out.println("[QA] Panel-Node-Snapshot geschrieben");
                        } catch (IOException ignored) { }
                        final PauseTransition third = new PauseTransition(Duration.millis(4000));
                        third.setOnFinished(done -> {
                            stage.close();
                            Platform.exit();
                        });
                        third.play();
                    });
                    second.play();
                });
                pause.play();
            } catch (IOException exception) {
                System.out.println("[QA] FEHLER: " + exception);
                Platform.exit();
            }
        });
    }

    private static String paletteItems(PanelFactory factory) {
        final Node node = factory.handle(PanelId.PALETTE).content().lookup(".combo-box");
        if (!(node instanceof ComboBox<?> combo)) return "(ComboBox nicht gefunden)";
        final StringBuilder names = new StringBuilder();
        for (final Object item : combo.getItems()) {
            if (!names.isEmpty()) names.append(", ");
            names.append(item instanceof TileSet tileSet ? tileSet.name : String.valueOf(item));
        }
        return names.isEmpty() ? "(leer)" : names.toString();
    }

    private static String paletteCanvasInfo(PanelFactory factory, Path dir) {
        final StringBuilder out = new StringBuilder();
        collectCanvases(factory.handle(PanelId.PALETTE).content(), out, dir);
        return out.toString();
    }

    private static void collectCanvases(Node node, StringBuilder out, Path dir) {
        if (node instanceof javafx.scene.canvas.Canvas canvas) {
            final javafx.scene.image.WritableImage buffer = canvas.snapshot(null, null);
            final javafx.scene.image.PixelReader pr = buffer.getPixelReader();
            try {
                javax.imageio.ImageIO.write(javafx.embed.swing.SwingFXUtils.fromFXImage(buffer, null),
                        "png", dir.resolve("canvas-buffer.png").toFile());
            } catch (java.io.IOException ignored) { }
            out.append("Canvas ").append(Integer.toHexString(System.identityHashCode(canvas)))
                    .append(" ").append((int) canvas.getWidth()).append('x').append((int) canvas.getHeight())
                    .append(" visible=").append(canvas.isVisible())
                    .append(" pix(20,20)=#").append(Integer.toHexString(pr.getArgb(20, 20)))
                    .append(" pix(12,22)=#").append(Integer.toHexString(pr.getArgb(12, 22)))
                    .append(" pix(20,120)=#").append(Integer.toHexString(pr.getArgb(20, Math.min(120, (int) canvas.getHeight() - 1))))
                    .append("; ");
        }
        if (node instanceof javafx.scene.Parent parent) {
            for (final Node child : parent.getChildrenUnmodifiable()) collectCanvases(child, out, dir);
        }
    }

    private static Path createTilesetImage(Path file) throws IOException {
        Files.createDirectories(file.getParent());
        final BufferedImage image = new BufferedImage(128, 128, BufferedImage.TYPE_INT_RGB);
        for (int row = 0; row < 4; row++) {
            for (int column = 0; column < 4; column++) {
                final int color = 0x3050 << (column % 2) | 0x80 * row << 3 | (32 * column + 96 * row + 64);
                for (int y = row * 32; y < row * 32 + 32; y++) {
                    for (int x = column * 32; x < column * 32 + 32; x++) {
                        final boolean border = x % 32 == 0 || y % 32 == 0;
                        image.setRGB(x, y, border ? 0x101010 : color);
                    }
                }
            }
        }
        ImageIO.write(image, "png", file.toFile());
        return file;
    }

    private static void snapshot(Stage stage, Path file) {
        try {
            Files.createDirectories(file.toAbsolutePath().getParent());
            final WritableImage image = stage.getScene().snapshot(null);
            ImageIO.write(SwingFXUtils.fromFXImage(image, null), "png", file.toFile());
            System.out.println("[QA] Screenshot: " + file);
        } catch (IOException | RuntimeException exception) {
            System.out.println("[QA] Screenshot fehlgeschlagen: " + exception.getMessage());
        }
    }

    private static void captureScreen(Stage stage, Path file) {
        // Bewusst ohne java.awt.Robot: der Mischbetrieb AWT+JavaFX hängt unter X11.
        snapshot(stage, file);
    }

    private static void deleteRecursively(Path root) throws IOException {
        if (!Files.exists(root)) return;
        try (Stream<Path> stream = Files.walk(root)) {
            for (final Path path : stream.sorted(Comparator.reverseOrder()).toList()) Files.deleteIfExists(path);
        }
    }

    @Override
    public void stop() {
        if (container != null) container.close();
        System.exit(exitCode);
    }
}
