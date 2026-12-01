% Script de Animación y Procesamiento de Spline Cúbico - Sistema Ball & Plate
% Requiere el paquete 'instrument' (pkg install -forge instrument)
pkg load instrument-control;

port = "COM4";
baudrate = 115200;

printf("Intentando conectar con el ESP32 en el puerto %s...\n", port);

try
    s = serialport(port, baudrate);
    configureTerminator(s, "LF");
    flush(s);

    % Inicializar figura de visualización
    figure('Name', 'Animación Virtual - Ball & Plate (15x9 cm)', 'Position', [100, 100, 1000, 500]);

    anim_data = [];
    capturando = true;

    printf("Esperando inicio de animación desde el ESP32...\n");

    while capturando
        if s.NumBytesAvailable > 0
            line = strtrim(readline(s));

            % Detectar comandos de estado impresos por el ESP32
            if strcmp(line, "CMD:INICIO_ANIMACION_UNICA")
                printf("¡Animación iniciada! Capturando frames...\n");
                anim_data = []; % Limpiar buffer anterior
            elseif startsWith(line, "ANIM:")
                % Extraer valores CSV: [EsferaX, EsferaY, AnguloX, AnguloY]
                val_str = strrep(line, "ANIM:", "");
                vals = sscanf(val_str, "%f,%f,%f,%f");

                if length(vals) == 4
                    anim_data(end+1, :) = vals';

                    % Renderizar en tiempo real cada frame capturado
                    clf;

                    % --- GRÁFICA 1: Plano del Plato (15x9 cm) y Esfera (Radio 1 cm) ---
                    subplot(1, 2, 1);
                    hold on;
                    grid on;
                    axis([-8 8 -5 5]); % Margen un poco mayor a los límites de 15x9 cm
                    axis square;
                    title('Trayectoria Virtual (Spline Cúbico)');
                    xlabel('Eje X (cm)');
                    ylabel('Eje Y (cm)');

                    % Dibujar los límites del plato (15 cm ancho x 9 cm alto)
                    rectangle('Position', [-7.5, -4.5, 15.0, 9.0], 'EdgeColor', 'k', 'LineWidth', 2, 'Curvature', 0.05);
                    plot(0, 0, 'r+', 'MarkerSize', 10, 'LineWidth', 1.5); % Centro del plato

                    % Trazar la trayectoria histórica de la esfera si hay datos
                    if size(anim_data, 1) > 1
                        plot(anim_data(:, 1), anim_data(:, 2), 'b--', 'LineWidth', 1.5);
                    end

                    % Dibujar la esfera actual (Radio = 1 cm -> Diámetro de 2 cm en la escala)
                    theta = linspace(0, 2*pi, 30);
                    circX = vals(1) + 1.0 * cos(theta);
                    circY = vals(2) + 1.0 * sin(theta);
                    fill(circX, circY, 'r', 'FaceAlpha', 0.6);
                    plot(vals(1), vals(2), 'ko', 'MarkerSize', 4, 'MarkerFaceColor', 'k');

                    % --- GRÁFICA 2: Comparativa de Inclinación de Ejes (±15°) ---
                    subplot(1, 2, 2);
                    grid on;
                    hold on;
                    title('Inclinación de Ejes (Máx ±15°)');
                    xlabel('Frames de Animación');
                    ylabel('Ángulo de Inclinación (°)');
                    axis([0, max(50, size(anim_data, 1)), 70, 110]);

                    if size(anim_data, 1) > 0
                        plot(anim_data(:, 3), 'r-', 'LineWidth', 1.5, 'DisplayName', 'Eje X (\alpha)');
                        plot(anim_data(:, 4), 'g-', 'LineWidth', 1.5, 'DisplayName', 'Eje Y (\beta)');
                        legend('Location', 'northeast');
                    end

                    drawnow;
                end
            elseif strcmp(line, "CMD:ANIMACION_COMPLETADA_Y_CONGELADA")
                printf("¡Animación completada con éxito! Gráfica congelada en posición final.\n");
                capturando = false; % Salir del bucle pero mantener la ventana abierta
            endif
        endif
    endwhile

    clear s;
    printf("Puerto COM4 cerrado de forma segura. La ventana permanecerá abierta.\n");

catch err
    disp("Error al conectar o procesar el puerto COM4:");
    disp(err.message);
end_try_catch
