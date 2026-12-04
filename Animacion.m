pkg load instrument-control;

port = "COM4";
baudrate = 115200;

printf("Conectando al ESP32 en el puerto %s...\n", port);

try
    s = serialport(port, baudrate);
    configureTerminator(s, "LF");
    flush(s);

    figure('Name', 'Animación de Gemelo Digital', 'Position', [40, 40, 1300, 720]);

    anim_data = []; % [t_seg, x_cm, y_cm, angX_deg, angY_deg]
    nodos_xy = [];
    capturando = true;
    frame_count = 0;
    skip_frames = 2; % Actualiza pantalla cada 2 tramas para máxima fluidez

    printf("Esperando inicio de registro y animacion...\n");

    while capturando
        if s.NumBytesAvailable > 0
            line = strtrim(readline(s));

            if strcmp(line, "CMD:INICIO_REGISTRO")
                nodos_xy = [];
                printf("Modo registro activo...\n");
            elseif startsWith(line, "PUNTO:")
                vals_p = sscanf(strrep(line, "PUNTO:", ""), "%d,%f,%f");
                if length(vals_p) == 3
                    nodos_xy(end+1, :) = [vals_p(2), vals_p(3)];
                endif
            elseif strcmp(line, "CMD:INICIO_ANIMACION_UNICA")
                printf("Ejecutando animacion 3D...\n");
                anim_data = [];
                frame_count = 0;
            elseif startsWith(line, "ANIM:")
                vals = sscanf(strrep(line, "ANIM:", ""), "%f,%f,%f,%f,%f");

                if length(vals) == 5
                    anim_data(end+1, :) = vals';
                    frame_count++;

                    % Renderizar aplicando control de fluidez
                    if mod(frame_count, skip_frames) == 0 || strcmp(line, "CMD:ANIMACION_COMPLETADA_Y_CONGELADA")
                        t_act = vals(1);
                        x_act = vals(2);
                        y_act = vals(3);
                        ax_deg = vals(4);
                        ay_deg = vals(5);

                        clf;

                        % --- 1. TRAYECTORIA 2D (SPLINE CÚBICO) ---
                        subplot(2, 2, 1);
                        hold on; grid on; axis equal;
                        axis([-8.5 8.5 -5.5 5.5]);
                        title('1. Trayectoria Spline Cubico (15x9 cm)');
                        xlabel('X (cm)'); ylabel('Y (cm)');
                        rectangle('Position', [-7.5, -4.5, 15.0, 9.0], 'EdgeColor', 'k', 'LineWidth', 2);
                        plot(0, 0, 'k+', 'MarkerSize', 8);
                        if ~isempty(nodos_xy)
                            plot(nodos_xy(:, 1), nodos_xy(:, 2), 'go', 'MarkerSize', 6, 'MarkerFaceColor', 'g');
                        endif
                        if size(anim_data, 1) > 1
                            plot(anim_data(:, 2), anim_data(:, 3), 'b-', 'LineWidth', 2);
                        endif
                        theta = linspace(0, 2*pi, 30);
                        fill(x_act + 1.0*cos(theta), y_act + 1.0*sin(theta), 'r', 'FaceAlpha', 0.65);

                        % --- 2. ÁNGULOS DE INCLINACIÓN VS TIEMPO (s) ---
                        subplot(2, 2, 2);
                        hold on; grid on;
                        title('2. Angulos de Inclinacion (Base 0°, Max ±15°)');
                        xlabel('Tiempo (s)'); ylabel('Angulo (°)');
                        axis([0, max(5.0, t_act), -16, 16]);
                        plot([0, max(5.0, t_act)], [0, 0], 'k--');
                        plot([0, max(5.0, t_act)], [15, 15], 'r:');
                        plot([0, max(5.0, t_act)], [-15, -15], 'r:');
                        plot(anim_data(:, 1), anim_data(:, 4), 'b-', 'LineWidth', 1.8, 'DisplayName', 'Eje X (\alpha)');
                        plot(anim_data(:, 1), anim_data(:, 5), 'm-', 'LineWidth', 1.8, 'DisplayName', 'Eje Y (\beta)');
                        legend('Location', 'northeast');

                        % --- 3. VISTA ISOMÉTRICA 3D DEL PLANO INCLINÁNDOSE CON LA ESFERA ---
                        subplot(2, 2, 3);
                        hold on; grid on;
                        title('3. Vista Isometrica 3D del Plato');
                        xlabel('X (cm)'); ylabel('Y (cm)'); zlabel('Z (cm)');
                        axis([-8 8 -8 8 -4 4]);
                        view(35, 25); % Ángulo de perspectiva isométrica

                        % Generar malla rectangular del plato de 15x9 cm rotada por los ángulos alpha y beta
                        [X_m, Y_m] = meshgrid(linspace(-7.5, 7.5, 10), linspace(-4.5, 4.5, 10));
                        radX = deg2rad(ax_deg);
                        radY = deg2rad(ay_deg);
                        % Inclinación aproximada del plano cartesiano 3D
                        Z_m = X_m * sin(radX) + Y_m * sin(radY);

                        surf(X_m, Y_m, Z_m, 'FaceColor', [0.85 0.85 0.85], 'EdgeColor', [0.4 0.4 0.4], 'FaceAlpha', 0.8);

                        % Posición Z de la esfera sobre el plato inclinado
                        z_esfera = x_act * sin(radX) + y_act * sin(radY) + 1.0; % Elevada por su radio de 1 cm
                        plot3(x_act, y_act, z_esfera, 'ro', 'MarkerSize', 10, 'MarkerFaceColor', 'r');

                        % --- 4. RAPIDEZ TANGENCIAL DE LA ESFERA VS TIEMPO ---
                        subplot(2, 2, 4);
                        hold on; grid on;
                        title('4. Rapidez Tangencial');
                        xlabel('Tiempo (s)'); ylabel('Rapidez (cm/s)');
                        if size(anim_data, 1) > 1
                            dt_vec = diff(anim_data(:, 1));
                            dt_vec(dt_vec == 0) = 0.02;
                            vx = diff(anim_data(:, 2)) ./ dt_vec;
                            vy = diff(anim_data(:, 3)) ./ dt_vec;
                            v_mag = sqrt(vx.^2 + vy.^2);
                            plot(anim_data(2:end, 1), v_mag, 'r-', 'LineWidth', 1.8);
                            axis([0, max(5.0, t_act), 0, max(10, max(v_mag)*1.2)]);
                        else
                            axis([0, 5.0, 0, 10]);
                        endif

                        drawnow;
                    endif
                endif
            elseif strcmp(line, "CMD:ANIMACION_COMPLETADA_Y_CONGELADA")
                printf("Animacion 3D completada en t = %.2f s.\n", anim_data(end, 1));
                capturando = false;
            endif
        endif
    endwhile

    clear s;
catch err
    disp("Error en COM4:");
    disp(err.message);
end_try_catch
