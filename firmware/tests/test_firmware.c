#include "bsp_stm32h723.h"
#include "encoder.h"
#include "identification.h"
#include "pid_controller.h"
#include "protocol.h"
#include "root_locus.h"
#include "safety_fsm.h"
#include "simulation.h"
#include "supervisor.h"
#include "tasks.h"
#include "tustin.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_pid_controller(void) {
    PidParams p = {
        .kp = 0.002,
        .ki = 0.01,
        .kd = 0.0002,
        .tf = 0.02,
        .kaw = 2.0,
        .ts = 0.02,
        .u_min = 0.0,
        .u_max = 0.75,
        .u_bias = 0.0,
    };
    assert(pid_params_valid(&p));

    PidState st;
    pid_reset(&st);

    /* Bumpless transfer from manual duty 0.35 */
    assert(pid_init_bumpless(&st, &p, 500.0, 0.35, 0.0));
    PidOutput out0 = pid_step(&st, &p, 500.0, 500.0);
    assert(out0.valid);
    assert(fabs(out0.u - 0.35) < 1e-9);

    /* Saturation & anti-windup back-calculation */
    PidParams p_no_aw = p;
    p_no_aw.kaw = 0.0;
    PidState st_no_aw = st;
    for (int k = 0; k < 50; k++) {
        PidOutput out = pid_step(&st, &p, 1000.0, 0.0);
        PidOutput out_no_aw = pid_step(&st_no_aw, &p_no_aw, 1000.0, 0.0);
        assert(out.valid && out_no_aw.valid);
        assert(out.saturated);
        assert(out.u <= p.u_max + 1e-12);
        assert(out.u >= p.u_min - 1e-12);
    }
    assert(st.integral < st_no_aw.integral); /* Anti-windup strictly bounds integral */
    assert(st.integral < 5.0);

    /* NaN input safety */
    PidOutput bad = pid_step(&st, &p, NAN, 100.0);
    assert(!bad.valid);
    assert(bad.u == 0.0);
}

static void test_tustin_equivalence(void) {
    TustinCoeffs c;
    assert(tustin_compute_pid(1.5, 4.0, 0.2, 0.05, 0.02, &c));
    assert(c.valid);
    assert(fabs(1.0 + c.a1 + c.a2) < 1e-12); /* Integrator pole at z = 1 */

    /* Compare PI Tustin difference equation vs positional PID with r step, y = 0 */
    TustinCoeffs pi_c;
    assert(tustin_compute_pi(0.8, 3.2, 0.02, &pi_c));
    TustinState tst;
    tustin_reset(&tst);

    PidParams p = {
        .kp = 0.8,
        .ki = 3.2,
        .kd = 0.0,
        .tf = 0.0,
        .kaw = 0.0,
        .ts = 0.02,
        .u_min = -1000.0,
        .u_max = 1000.0,
        .u_bias = 0.0,
    };
    PidState pst;
    pid_reset(&pst);
    /* Pre-initialize both at e=0, y=0 */
    (void)pid_step(&pst, &p, 0.0, 0.0);
    (void)tustin_step(&tst, &pi_c, 0.0);

    for (int k = 0; k < 20; k++) {
        double r = 10.0;
        double u_tust = tustin_step(&tst, &pi_c, r);
        PidOutput u_pos = pid_step(&pst, &p, r, 0.0);
        assert(fabs(u_tust - u_pos.u) < 1e-9);
    }
}

static void test_identification_fopdt(void) {
    static IdSample samples[200];
    const double step_t = 0.5;
    const double u0 = 0.25;
    const double u1 = 0.55;
    const double y0 = 400.0;
    const double k_true = 1600.0;
    const double tau_true = 0.40;
    const double theta_true = 0.06;

    for (size_t i = 0; i < 200; i++) {
        double t = (double)i * 0.02;
        double u = (t >= step_t) ? u1 : u0;
        double t_rel = t - step_t;
        double y = y0;
        if (t_rel >= theta_true) {
            y += k_true * (u1 - u0) * (1.0 - exp(-(t_rel - theta_true) / tau_true));
        }
        samples[i] = (IdSample){.t_s = t, .u = u, .y = y};
    }

    IdFitOptions opts = {
        .step_time_s = step_t,
        .pre_window_s = 0.4,
        .steady_window_s = 0.5,
        .tau_min_s = 0.02,
        .tau_max_s = 5.0,
        .theta_max_s = 0.5,
        .max_iterations = 100U,
    };
    FopdtModel model;
    IdMetrics metrics;
    uint32_t iters = 0;
    assert(id_fit_fopdt(samples, 200U, &opts, &model, &metrics, &iters));
    assert(model.valid);
    assert(fabs(model.k_gain - k_true) < 25.0);
    assert(fabs(model.tau_s - tau_true) < 0.05);
    assert(fabs(model.theta_s - theta_true) < 0.03);
    assert(metrics.rmse < 5.0);
}

static void test_root_locus_and_simulation(void) {
    FopdtModel plant = {
        .k_gain = 1500.0,
        .tau_s = 0.40,
        .theta_s = 0.04,
        .u0 = 0.25,
        .u1 = 0.55,
        .y0 = 400.0,
        .yf = 850.0,
        .valid = true,
    };

    RlDesignResult lr;
    assert(rl_design_pid(&plant, 10.0, 1.2, 1U, &lr));
    assert(lr.has_valid_solution);
    assert(lr.branch_count > 0U);
    const RlCandidate *best = &lr.candidates[lr.best_index];
    assert(best->valid);
    assert(best->stable);
    assert(best->kp > 0.0 && best->ki > 0.0 && best->kd >= 0.0);
    assert(best->phase_error_rad < 1e-4);
    assert(best->max_residual < 1e-4);

    PidParams pid = {
        .kp = best->kp,
        .ki = best->ki,
        .kd = best->kd,
        .tf = best->tf,
        .kaw = 2.0,
        .ts = 0.02,
        .u_min = 0.0,
        .u_max = 0.85,
        .u_bias = 0.0,
    };
    SimConfig scfg = {
        .duration_s = 3.0,
        .step_time_s = 0.2,
        .initial_ref_rpm = 400.0,
        .step_ref_rpm = 800.0,
        .disturbance_time_s = 1.8,
        .disturbance_duration_s = 0.2,
        .disturbance_duty = -0.10,
        .dt_s = 0.02,
    };

    static SimResult sim_cont;
    static SimResult sim_disc;
    static SimResult sim_ol;
    assert(sim_run_open_loop_continuous(&plant, &scfg, 0.25, 0.55, &sim_ol));
    assert(sim_run_closed_loop_continuous(&plant, &pid, &scfg, &sim_cont));
    assert(sim_run_closed_loop_discrete(&plant, &pid, &scfg, &sim_disc));
    assert(sim_cont.is_simulated && sim_disc.is_simulated && sim_ol.is_simulated);
    assert(fabs(sim_disc.y_rpm[sim_disc.count - 1U] - 800.0) < 25.0);
}

static void test_encoder_and_safety(void) {
    EncoderConfig ecfg = {
        .ppr = 2U,
        .timer_freq_hz = 1000000U,
        .min_delta_ticks = 200U,
        .timeout_us = 200000U,
        .iir_alpha = 0.5f,
    };
    EncoderState est;
    encoder_init(&est);

    /* First edge sets reference, rpm_valid remains false */
    encoder_on_ic_edge(&est, &ecfg, 0xFFFFFF00U, 1000ULL);
    EncoderSample s0 = encoder_sample(&est, &ecfg, 1000ULL);
    assert(!s0.rpm_valid);
    assert(s0.pulse_count == 1U);

    /* Glitch edge (< 200 ticks) rejected */
    encoder_on_ic_edge(&est, &ecfg, 0xFFFFFF32U, 1050ULL);
    assert(est.pulse_count == 1U);

    /* Valid edge across uint32 overflow: delta = 50000 ticks -> 60e6/(2*50000) = 600 RPM */
    encoder_on_ic_edge(&est, &ecfg, 0xFFFFFF00U + 50000U, 51000ULL);
    EncoderSample s1 = encoder_sample(&est, &ecfg, 52000ULL);
    assert(s1.rpm_valid);
    assert(fabsf(s1.rpm_raw - 600.0f) < 0.1f);
    assert(s1.pulse_age_us == 1000U);

    /* Timeout clears validity */
    EncoderSample s_to = encoder_sample(&est, &ecfg, 300000ULL);
    assert(!s_to.rpm_valid);
    assert(s_to.rpm_raw == 0.0f);

    /* Safety state machine & ESTOP latching */
    SafetyContext saf;
    safety_init(&saf, 0ULL);
    safety_boot_complete(&saf, 100ULL);
    assert(saf.state == SAFETY_IDLE);
    assert(safety_set_mode(&saf, MODE_PID));
    assert(!safety_arm(&saf)); /* Checklist required */
    assert(safety_set_checklist(&saf, true));
    assert(safety_arm(&saf));
    assert(safety_start(&saf, 200ULL));
    assert(saf.state == SAFETY_PID);

    safety_estop(&saf);
    assert(saf.state == SAFETY_FAULT);
    assert((saf.fault_mask & FAULT_ESTOP) != 0U);
    safety_stop(&saf);
    assert(saf.state == SAFETY_FAULT); /* Still latched */
    assert(!safety_arm(&saf));
    assert(safety_reset_fault(&saf, 300ULL));
    assert(saf.state == SAFETY_IDLE);
}

typedef struct {
    uint64_t time_us;
    float last_duty;
    bool bridge_enabled;
    char tx_lines[32][PROTOCOL_MAX_FRAME_BYTES + 1U];
    size_t tx_count;
} MockHw;

static void mock_pwm(void *ctx, float d) { ((MockHw *)ctx)->last_duty = d; }
static void mock_en(void *ctx, bool en) { ((MockHw *)ctx)->bridge_enabled = en; }
static void mock_safe(void *ctx) {
    MockHw *hw = (MockHw *)ctx;
    hw->last_duty = 0.0f;
    hw->bridge_enabled = false;
}
static uint64_t mock_time(void *ctx) { return ((MockHw *)ctx)->time_us; }
static bool mock_tx(void *ctx, const char *line, size_t len) {
    MockHw *hw = (MockHw *)ctx;
    if (hw->tx_count < 32U && len <= PROTOCOL_MAX_FRAME_BYTES) {
        memcpy(hw->tx_lines[hw->tx_count], line, len);
        hw->tx_lines[hw->tx_count][len] = '\0';
        hw->tx_count++;
    }
    return true;
}

static void send_cmd(ControllerApp *app, const char *cmd) {
    app_process_rx_line(app, cmd, strlen(cmd));
}

static void test_protocol_and_app_integration(void) {
    /* Protocol negative tests matching web/src/lib/protocol.test.ts */
    ProtocolCommand pc;
    assert(!protocol_parse_command_line("{\"v\":2,\"id\":1,\"cmd\":\"STOP\"}", 28U, &pc));
    assert(!protocol_parse_command_line("{\"v\":1,\"id\":-1,\"cmd\":\"STOP\"}", 29U, &pc));
    assert(!protocol_parse_command_line("{", 1U, &pc));
    assert(protocol_parse_command_line(
        "{\"v\":1,\"id\":42,\"cmd\":\"DESIGN_LR\",\"args\":{\"model_id\":\"m1\",\"overshoot_pct\":10,\"settling_s\":1.5}}",
        94U,
        &pc));
    assert(pc.cmd == CMD_DESIGN_LR && pc.id == 42U);
    assert(fabs(pc.args.overshoot_pct - 10.0) < 1e-9);

    static MockHw hw;
    hw = (MockHw){.time_us = 1000ULL};
    BoardHal hal = {
        .ctx = &hw,
        .set_pwm_duty = mock_pwm,
        .set_bridge_enable = mock_en,
        .force_safe_outputs = mock_safe,
        .get_time_us = mock_time,
        .tx_line = mock_tx,
    };

    static ControllerApp app;
    app_init(&app, &hal);
    rtos_tasks_init(&app);
    assert(!hw.bridge_enabled && hw.last_duty == 0.0f);

    /* Run identification recording synthetic FOPDT step */
    send_cmd(&app, "{\"v\":1,\"id\":1,\"cmd\":\"SET_PPR\",\"args\":{\"ppr\":2}}");
    send_cmd(&app, "{\"v\":1,\"id\":2,\"cmd\":\"MODE\",\"args\":{\"mode\":\"IDENTIFICATION\"}}");
    send_cmd(&app, "{\"v\":1,\"id\":3,\"cmd\":\"ARM\",\"args\":{\"checklist_ok\":true}}");
    send_cmd(&app, "{\"v\":1,\"id\":4,\"cmd\":\"START\"}");
    send_cmd(&app, "{\"v\":1,\"id\":5,\"cmd\":\"IDENTIFY_START\",\"args\":{\"u0\":0.2,\"u1\":0.5}}");
    send_cmd(&app, "{\"v\":1,\"id\":6,\"cmd\":\"SET_DUTY\",\"args\":{\"duty\":0.5}}");
    assert(fabs((double)app.manual_duty - 0.5) > 1e-4); /* No baseline samples yet: step rejected. */

    /* Feed synthetic step samples into identification buffer */
    for (int k = 0; k < 80; k++) {
        hw.time_us += 20000ULL;
        double t = (double)k * 0.02;
        double y = 300.0 + (1200.0 * 0.3 * (1.0 - exp(-t / 0.30)));
        app.id_samples[k] = (IdSample){.t_s = t, .u = 0.5, .y = y};
    }
    app.id_sample_count = 80U;
    app.id_samples[0].t_s = 0.0;
    app.id_samples[0].u = 0.2;
    app.id_samples[0].y = 300.0;

    send_cmd(&app, "{\"v\":1,\"id\":7,\"cmd\":\"IDENTIFY_STOP\"}");
    send_cmd(&app, "{\"v\":1,\"id\":8,\"cmd\":\"STOP\"}");
    send_cmd(&app, "{\"v\":1,\"id\":9,\"cmd\":\"FIT_MODEL\"}");
    assert(app_math_step(&app));
    assert(app.active_model.valid);

    send_cmd(&app, "{\"v\":1,\"id\":10,\"cmd\":\"DESIGN_LR\",\"args\":{\"overshoot_pct\":10,\"settling_s\":1.2}}");
    assert(app_math_step(&app));
    assert(app.has_selected_candidate);

    send_cmd(&app, "{\"v\":1,\"id\":110,\"cmd\":\"DISCRETIZE_TUSTIN\",\"args\":{\"ts_s\":0.05}}");
    assert(!app.active_tustin.valid); /* TIM6 is fixed at 20 ms. */
    hw.tx_count = 0U;
    send_cmd(&app, "{\"v\":1,\"id\":11,\"cmd\":\"DISCRETIZE_TUSTIN\",\"args\":{\"ts_s\":0.02}}");
    assert(app.active_tustin.valid);
    assert(hw.tx_count == 2U);
    assert(strstr(hw.tx_lines[1], "\"a1\"") != NULL);

    send_cmd(&app, "{\"v\":1,\"id\":12,\"cmd\":\"SIMULATE\",\"args\":{\"rpm\":700,\"duration_s\":2.0}}");
    assert(app_math_step(&app));
    assert(app.last_sim.valid && app.last_sim.is_simulated);

    hw.tx_count = 0U;
    send_cmd(&app, "{\"v\":1,\"id\":13,\"cmd\":\"GET_RESULT\",\"args\":{\"chunk_index\":0}}");
    assert(hw.tx_count == 1U);
    assert(strstr(hw.tx_lines[0], "\"type\":\"JOB_RESULT\"") != NULL);
    assert(strstr(hw.tx_lines[0], "\"origin\":\"SIMULADO\"") != NULL);

    send_cmd(&app, "{\"v\":1,\"id\":14,\"cmd\":\"APPLY_DESIGN\"}");
    assert(app.has_applied_design);

    send_cmd(&app, "{\"v\":1,\"id\":15,\"cmd\":\"MODE\",\"args\":{\"mode\":\"PID\"}}");
    send_cmd(&app, "{\"v\":1,\"id\":16,\"cmd\":\"ARM\",\"args\":{\"checklist_ok\":true}}");
    send_cmd(&app, "{\"v\":1,\"id\":17,\"cmd\":\"SET_RPM\",\"args\":{\"rpm\":600}}");
    send_cmd(&app, "{\"v\":1,\"id\":18,\"cmd\":\"START\"}");

    hw.time_us += 20000ULL;
    rtos_on_tim2_capture_isr(&app, 10000U);
    hw.time_us += 20000ULL;
    rtos_on_tim2_capture_isr(&app, 60000U);
    app_control_tick(&app, 0.02f);
    assert(hw.bridge_enabled);

    hw.tx_count = 0U;
    app_telemetry_tick(&app);
    assert(hw.tx_count == 1U);
    assert(strstr(hw.tx_lines[0], "\"type\":\"TELEMETRY\"") != NULL);
    assert(strstr(hw.tx_lines[0], "\"pulse_age_us\":") != NULL);
    assert(strstr(hw.tx_lines[0], "\"dropped\":") != NULL);

    /* Core STM32H723 timer math helpers */
    uint32_t psc = 0U, arr = 0U, ic_psc = 0U;
    assert(stm32h723_calc_pwm_params(240000000U, 1000U, &psc, &arr));
    assert(240000000U / ((psc + 1U) * (arr + 1U)) == 1000U);
    assert(stm32h723_calc_counter_psc(240000000U, 1000000U, &ic_psc));
    assert(240000000U / (ic_psc + 1U) == 1000000U);
}

int main(void) {
    test_pid_controller();
    test_tustin_equivalence();
    test_identification_fopdt();
    test_root_locus_and_simulation();
    test_encoder_and_safety();
    test_protocol_and_app_integration();
    printf("Todos os testes nativos do firmware passaram.\n");
    return 0;
}
