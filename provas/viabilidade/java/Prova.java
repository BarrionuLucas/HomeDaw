import java.lang.management.ManagementFactory;
import java.util.ArrayList;

/** Carrega o motor nativo pela JVM, do mesmo jeito que o app em Compose vai fazer. */
public class Prova {

    static native String hospedarPlugin(String caminhoDoVst3);

    static native String tocarPistas(String pasta, int segundos);

    private static volatile boolean terminou = false;
    private static volatile Object lixo;

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("uso: java Prova <biblioteca do motor> <plugin.vst3> <pasta das pistas>");
            System.exit(2);
        }

        System.load(args[0]);

        System.out.println("Plugin VST3: " + hospedarPlugin(args[1]));
        System.out.println("32 pistas, JVM tranquila: " + tocarPistas(args[2], 20));

        long[] antes = coletas();
        gerarLixo();
        System.out.println("32 pistas, JVM sob pressao: " + tocarPistas(args[2], 20));
        terminou = true;
        long[] depois = coletas();

        System.out.printf("Coletas de lixo nesse periodo: %d, somando %d ms de pausa%n",
                depois[0] - antes[0], depois[1] - antes[1]);

        // O laco de mensagens do motor nunca termina sozinho, entao a prova encerra o processo.
        Runtime.getRuntime().halt(0);
    }

    /** Enche a memoria de proposito, para forcar pausas da JVM enquanto o audio toca. */
    private static void gerarLixo() {
        Thread thread = new Thread(() -> {
            var guardados = new ArrayList<byte[]>();

            while (!terminou) {
                for (int i = 0; i < 200; i++) {
                    lixo = new byte[64 * 1024];
                }

                guardados.add(new byte[256 * 1024]);

                if (guardados.size() > 400) {
                    guardados.clear();
                }

                try {
                    Thread.sleep(2);
                } catch (InterruptedException e) {
                    return;
                }
            }
        });

        thread.setDaemon(true);
        thread.start();
    }

    private static long[] coletas() {
        long quantidade = 0;
        long pausa = 0;

        for (var coletor : ManagementFactory.getGarbageCollectorMXBeans()) {
            quantidade += coletor.getCollectionCount();
            pausa += coletor.getCollectionTime();
        }

        return new long[] {quantidade, pausa};
    }
}
