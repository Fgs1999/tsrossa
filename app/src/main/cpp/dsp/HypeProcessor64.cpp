#include "HypeProcessor64.h"

#include <cmath>

HypeProcessor64::HypeProcessor64() {
    for (int b = 0; b < kNumBands; ++b) {
        compMode[b].store(1);
        body[b].store(0.5);
        transient[b].store(0.5);
        maxGain[b].store(6.0);
        gateThreshold[b].store(-40.0);
        parallelGate[b].store(false);
        harmMode[b].store(0);
        drive[b].store(1.0);
        intensity[b].store(0.5);
        widthDry[b].store(1.0);
        widthWet[b].store(1.0);
        gainReductionDb[b].store(0.0);
        thdPercent[b].store(0.0);
    }
}

void HypeProcessor64::prepare(double sampleRate, int maxBlockFrames) {
    if (sampleRate <= 0.0) sampleRate = 48000.0;
    sampleRate_ = sampleRate;
    maxFrames_ = maxBlockFrames > 0 ? maxBlockFrames : 4096;

    // reset states
    for (int c = 0; c < 2; ++c) {
        for (int i = 0; i < 11; ++i) {
            xov_[c][i].s1 = 0.0;
            xov_[c][i].s2 = 0.0;
        }
        toneLp_[c].s1 = toneLp_[c].s2 = 0.0;
        toneHp_[c].s1 = toneHp_[c].s2 = 0.0;
    }
    for (int b = 0; b < kNumBands; ++b) {
        compEnv_[b] = 0.0;
        gateW_[b] = 1.0;
        satEnv2_[b] = 0.0;
        ehPrev_[b] = std::pow(10.0, -70.0/20.0);
        muPrev_[b] = 0.0;
        for (int c = 0; c < 2; ++c) {
            satPrevIn_[c][b] = 0.0;
            satU1_[c][b] = 0.0;
            satU2_[c][b] = 0.0;
            dcWprev_[c][b] = 0.0;
            dcYprev_[c][b] = 0.0;
            dryPrevIn_[c][b] = 0.0;
        }
    }
    agPdry_ = 0.0;
    agPwet_ = 0.0;
    agGain_ = 1.0;
    agGainSmooth_ = 1.0;

    // smoothers coeffs
    const double fs = sampleRate_;
    sFc1_.setCoeff(0.010, fs);
    sFc2_.setCoeff(0.010, fs);
    sMix_.setCoeff(0.005, fs);
    sTarget_.setCoeff(0.005, fs);
    sTone_.setCoeff(0.005, fs);
    for (int b = 0; b < kNumBands; ++b) {
        sBody_[b].setCoeff(0.005, fs);
        sTrans_[b].setCoeff(0.005, fs);
        sMaxGain_[b].setCoeff(0.005, fs);
        sDrive_[b].setCoeff(0.005, fs);
        sIntensity_[b].setCoeff(0.005, fs);
        sWidthDry_[b].setCoeff(0.005, fs);
        sWidthWet_[b].setCoeff(0.005, fs);
        sGateThr_[b].setCoeff(0.005, fs);
    }

    // init smoother currents to targets
    sFc1_.cur = sFc1_.tgt = clampd(fc1.load(), 20.0, 0.45*fs*0.5);
    sFc2_.cur = sFc2_.tgt = clampd(fc2.load(), 100.0, 0.45*fs);
    sMix_.cur = sMix_.tgt = hypeMix.load();
    sTarget_.cur = sTarget_.tgt = targetDb.load();
    sTone_.cur = sTone_.tgt = tone.load();
    for (int b = 0; b < kNumBands; ++b) {
        sBody_[b].cur = sBody_[b].tgt = body[b].load();
        sTrans_[b].cur = sTrans_[b].tgt = transient[b].load();
        sMaxGain_[b].cur = sMaxGain_[b].tgt = maxGain[b].load();
        sDrive_[b].cur = sDrive_[b].tgt = drive[b].load();
        sIntensity_[b].cur = sIntensity_[b].tgt = intensity[b].load();
        sWidthDry_[b].cur = sWidthDry_[b].tgt = widthDry[b].load();
        sWidthWet_[b].cur = sWidthWet_[b].tgt = widthWet[b].load();
        sGateThr_[b].cur = sGateThr_[b].tgt = gateThreshold[b].load();
    }
}

void HypeProcessor64::svfStep(double x, double fc, double fs, SvfState &st,
                              double &lp, double &hp, double &ap) {
    double g = std::tan(kPi * fc / fs);
    if (!std::isfinite(g)) g = 1.0;
    const double k = 1.4142135623730951;
    const double denom = 1.0 + g * (g + k);
    const double a1 = 1.0 / denom;
    const double a2 = g * a1;
    const double a3 = g * a2;
    const double v3 = x - st.s2;
    const double v1 = a1 * st.s1 + a2 * v3;
    const double v2 = st.s2 + a2 * st.s1 + a3 * v3;
    st.s1 = 2.0 * v1 - st.s1;
    st.s2 = 2.0 * v2 - st.s2;
    lp = v2;
    hp = x - k * v1 - v2;
    ap = x - 2.0 * k * v1;
}

double HypeProcessor64::clampd(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Antiderivatives
void HypeProcessor64::adaaF_satur8(double u, double &f, double &F1, double &F2) {
    const double su = std::sqrt(1.0 + u*u);
    f = u / su;
    F1 = su;
    F2 = 0.5 * (u * su + std::asinh(u));
}
void HypeProcessor64::adaaF_sine(double u, double gamma, double &f, double &F1, double &F2) {
    f = std::sin(gamma * u) / gamma;
    F1 = -std::cos(gamma * u) / (gamma * gamma);
    F2 = -std::sin(gamma * u) / (gamma * gamma * gamma);
}
void HypeProcessor64::adaaF_even(double u, double &f, double &F1, double &F2) {
    f = (u*u) / (1.0 + u*u);
    F1 = u - std::atan(u);
    F2 = 0.5*u*u - u*std::atan(u) + 0.5*std::log(1.0 + u*u);
}

static void msWidth(double L, double R, double w, double &Lo, double &Ro) {
    const double M = 0.5*(L+R);
    const double S = 0.5*(L-R);
    Lo = M + w*S;
    Ro = M - w*S;
}

void HypeProcessor64::processBlock(double *left, double *right, int numFrames) {
    if (numFrames <= 0) return;
    const bool isEnabled = enabled.load(std::memory_order_relaxed);
    // Update targets from atomics
    sMix_.setTarget(hypeMix.load(std::memory_order_relaxed));
    sTarget_.setTarget(targetDb.load(std::memory_order_relaxed));
    sTone_.setTarget(tone.load(std::memory_order_relaxed));
    sFc1_.setTarget(fc1.load(std::memory_order_relaxed));
    sFc2_.setTarget(fc2.load(std::memory_order_relaxed));
    for (int b = 0; b < kNumBands; ++b) {
        sBody_[b].setTarget(body[b].load(std::memory_order_relaxed));
        sTrans_[b].setTarget(transient[b].load(std::memory_order_relaxed));
        sMaxGain_[b].setTarget(maxGain[b].load(std::memory_order_relaxed));
        sDrive_[b].setTarget(drive[b].load(std::memory_order_relaxed));
        sIntensity_[b].setTarget(intensity[b].load(std::memory_order_relaxed));
        sWidthDry_[b].setTarget(widthDry[b].load(std::memory_order_relaxed));
        sWidthWet_[b].setTarget(widthWet[b].load(std::memory_order_relaxed));
        sGateThr_[b].setTarget(gateThreshold[b].load(std::memory_order_relaxed));
    }

    const double fs = sampleRate_;
    const double eps = 1e-5;

    // Mode ratios
    auto modeRatios = [&](int mode, double bodyv, double &Rd, double &Ru) {
        switch (mode) {
            case 0: Rd=1.5; Ru=1.2; break;
            case 1: Rd=3.0; Ru=2.0; break;
            case 2: Rd=5.0; Ru=2.5; break;
            case 3: Rd=10.0; Ru=1.0; break;
            case 4: Rd=2.5; Ru=2.5; break;
            default: Rd=2.0; Ru=1.5; break;
        }
        // body scales ratios slightly
        Rd = 1.0 + (Rd-1.0)*(0.5 + 0.5*bodyv);
        Ru = 1.0 + (Ru-1.0)*(0.5 + 0.5*bodyv);
        if (Rd < 1.0) Rd = 1.0;
        if (Ru < 1.0) Ru = 1.0;
    };

    for (int f = 0; f < numFrames; ++f) {
        // smooth params
        const double fc2raw = sFc2_.tick();
        const double fc1raw = sFc1_.tick();
        double fc1s = clampd(fc1raw, 20.0, 0.4*fc2raw);
        double fc2target = fc2raw;
        double fc2min = 2.5 * fc1s;
        double fc2max = 0.45 * fs;
        if (fc2min > fc2max) fc2min = fc2max * 0.5;
        const double fc2s = clampd(fc2target, fc2min, fc2max);
        // re-clamp fc1 against fc2
        const double fc1f = clampd(fc1s, 20.0, 0.4 * fc2s);
        const double fc2f = clampd(fc2s, 2.5 * fc1f, 0.45 * fs);

        const double mix = clampd(sMix_.tick(), 0.0, 1.0);
        const double Tdb = sTarget_.tick();
        const double tonev = clampd(sTone_.tick(), -1.0, 1.0);

        double bodyv[kNumBands], transv[kNumBands], maxgainv[kNumBands];
        double drivev[kNumBands], intensityv[kNumBands];
        double wdryv[kNumBands], wwetv[kNumBands], gatethrv[kNumBands];
        for (int b = 0; b < kNumBands; ++b) {
            bodyv[b] = clampd(sBody_[b].tick(), 0.0, 1.0);
            transv[b] = clampd(sTrans_[b].tick(), 0.0, 1.0);
            maxgainv[b] = clampd(sMaxGain_[b].tick(), 0.0, 24.0);
            drivev[b] = std::max(1e-6, sDrive_[b].tick());
            intensityv[b] = clampd(sIntensity_[b].tick(), 0.0, 1.0);
            wdryv[b] = clampd(sWidthDry_[b].tick(), 0.0, 2.0);
            wwetv[b] = clampd(sWidthWet_[b].tick(), 0.0, 2.0);
            gatethrv[b] = sGateThr_[b].tick();
        }

        if (!isEnabled) {
            // bypass: pass through
            // still update smoothers? done
            continue;
        }

        // Read inputs
        double xL = left[f];
        double xR = right[f];

        // Crossover per channel
        // We'll compute bands for L and R
        double bandIn[2][kNumBands]; // [ch][band]
        double dryAligned[2];
        for (int c = 0; c < 2; ++c) {
            double x = (c == 0) ? xL : xR;
            // Low: AP(fc2) after LP(fc1) twice
            double lp1, hp1, ap1;
            svfStep(x, fc1f, fs, xov_[c][0], lp1, hp1, ap1);
            double lp2, hp2, ap2;
            svfStep(lp1, fc1f, fs, xov_[c][1], lp2, hp2, ap2);
            double lp3, hp3, ap3;
            svfStep(lp2, fc2f, fs, xov_[c][2], lp3, hp3, ap3); // ap3 is AP output
            double low = ap3;
            // MH: HP fc1 twice
            double h1,hp,hp_;
            svfStep(x, fc1f, fs, xov_[c][3], lp1, h1, ap1);
            svfStep(h1, fc1f, fs, xov_[c][4], lp2, hp_, ap2);
            double mh = hp_;
            // Mid: LP fc2 twice on MH
            svfStep(mh, fc2f, fs, xov_[c][5], lp1, hp1, ap1);
            svfStep(lp1, fc2f, fs, xov_[c][6], lp2, hp2, ap2);
            double mid = lp2;
            // High: HP fc2 twice on MH
            svfStep(mh, fc2f, fs, xov_[c][7], lp1, hp1, ap1);
            svfStep(hp1, fc2f, fs, xov_[c][8], lp2, hp2, ap2);
            double high = hp2;
            // Dry aligned: AP fc1 then AP fc2
            svfStep(x, fc1f, fs, xov_[c][9], lp1, hp1, ap1);
            svfStep(ap1, fc2f, fs, xov_[c][10], lp2, hp2, ap2);
            double dryA = ap2;

            bandIn[c][0] = low;
            bandIn[c][1] = mid;
            bandIn[c][2] = high;
            dryAligned[c] = dryA;
        }

        // Per band processing
        double wetSumL = 0.0, wetSumR = 0.0;
        double drySumL = 0.0, drySumR = 0.0;

        for (int b = 0; b < kNumBands; ++b) {
            // Comp params
            const int cm = compMode[b].load(std::memory_order_relaxed);
            double Rd, Ru;
            modeRatios(cm, bodyv[b], Rd, Ru);
            // attack/release from transient/body
            const double tauAtt = 0.0002 + 0.035 * transv[b] * transv[b];
            const double tauRel = 0.04 + 0.21 * bodyv[b]; // 0.04..0.25
            const double alphaAtt = 1.0 - std::exp(-1.0 / (tauAtt * fs));
            const double alphaRel = 1.0 - std::exp(-1.0 / (tauRel * fs));

            // Detection
            double xLb = bandIn[0][b];
            double xRb = bandIn[1][b];
            double xdet = std::sqrt((xLb*xLb + xRb*xRb) * 0.5 + 1e-24);
            // envelope
            if (xdet > compEnv_[b]) {
                compEnv_[b] = (1.0 - alphaAtt) * compEnv_[b] + alphaAtt * xdet;
            } else {
                compEnv_[b] = (1.0 - alphaRel) * compEnv_[b] + alphaRel * xdet;
            }
            const double Lenv = compEnv_[b];
            const double Ldb = 20.0 * std::log10(std::max(Lenv, 1e-7));

            // Gate
            const double Wg = 6.0;
            double wraw = (Ldb - (gatethrv[b] - Wg*0.5)) / Wg;
            wraw = clampd(wraw, 0.0, 1.0);
            const double tauGrel = 0.080;
            const double alphaG = 1.0 - std::exp(-1.0 / (tauGrel * fs));
            // smooth gate with release (one-pole toward wraw but slow release)
            if (wraw > gateW_[b]) {
                gateW_[b] = wraw; // fast attack
            } else {
                gateW_[b] = (1.0 - alphaG) * gateW_[b] + alphaG * wraw;
            }
            const double wgate = gateW_[b];

            // Compression gains
            const double T = Tdb;
            const double delta = Ldb - T;
            const double W = 6.0;
            // downward
            double Gdown = 0.0;
            if (delta <= -W*0.5) Gdown = 0.0;
            else if (delta >= W*0.5 || W <= 0.01) Gdown = (1.0/Rd - 1.0) * delta;
            else {
                const double u = delta + W*0.5;
                Gdown = (1.0/Rd - 1.0) * (u*u) / (2.0*W);
            }
            // upward raw
            double GupRaw = 0.0;
            if (delta >= W*0.5) GupRaw = 0.0;
            else if (delta <= -W*0.5 || W <= 0.01) GupRaw = (1.0 - 1.0/Ru) * (-delta);
            else {
                const double v = -delta + W*0.5;
                GupRaw = (1.0 - 1.0/Ru) * (v*v) / (2.0*W);
            }
            double Gup = 0.0;
            const double Gmax = maxgainv[b];
            if (Gmax > 0.0) {
                Gup = Gmax * std::tanh(GupRaw / Gmax);
            }
            const double GcompDb = Gdown + Gup;
            const double gcomp = std::pow(10.0, GcompDb / 20.0);

            // Apply comp to band signal
            double compL = gcomp * xLb;
            double compR = gcomp * xRb;

            // Gate mix
            double gateOutL, gateOutR;
            if (parallelGate[b].load(std::memory_order_relaxed)) {
                gateOutL = wgate * compL + (1.0 - wgate) * xLb;
                gateOutR = wgate * compR + (1.0 - wgate) * xRb;
            } else {
                gateOutL = wgate * compL;
                gateOutR = wgate * compR;
            }

            // Saturator (Trajectory + ADAA2) per channel
            // Envelope RMS of gateOut? Use input to saturator = gateOut
            const double alphaEnv = 1.0 - std::exp(-1.0 / (0.025 * fs));
            const double Ef = std::pow(10.0, -70.0/20.0);
            // update env power
            const double instPow = (gateOutL*gateOutL + gateOutR*gateOutR) * 0.5;
            satEnv2_[b] = (1.0 - alphaEnv) * satEnv2_[b] + alphaEnv * instPow;
            const double Ehat = std::max(std::sqrt(satEnv2_[b]), Ef);
            const double mu = satEnv2_[b] / (satEnv2_[b] + Ef*Ef);
            const double EhatPrev = (ehPrev_[b] > 0.0) ? ehPrev_[b] : Ehat;
            const double muPrev = muPrev_[b];

            const int hm = harmMode[b].load(std::memory_order_relaxed);
            const double gamma = drivev[b];
            const double Iint = intensityv[b];

            // per channel saturator
            double satOut[2];
            for (int c = 0; c < 2; ++c) {
                double xin = (c == 0) ? gateOutL : gateOutR;
                double u = (Ehat > 0.0) ? (gamma / Ehat) * xin : 0.0;

                // ADAA2
                // D1 helper
                auto D1 = [&](double a, double bb) -> double {
                    double fa,fb,F1a,F1b,F2a,F2b;
                    // need F2 for both; F1 not needed for D1 except degenerate
                    if (hm == 0) { double f; adaaF_satur8(a, f, F1a, F2a); adaaF_satur8(bb, f, F1b, F2b); }
                    else if (hm == 1) { double f, g=3.141592653589793/2.0; adaaF_sine(a, g, f, F1a, F2a); adaaF_sine(bb, g, f, F1b, F2b); }
                    else { double f; adaaF_even(a, f, F1a, F2a); adaaF_even(bb, f, F1b, F2b); }
                    if (std::abs(a - bb) > eps) {
                        return (F2a - F2b) / (a - bb);
                    } else {
                        double midu = (a + bb) * 0.5;
                        if (hm == 0) { double f; adaaF_satur8(midu, f, F1a, F2a); return F1a; }
                        else if (hm == 1) { double f, g=3.141592653589793/2.0; adaaF_sine(midu, g, f, F1a, F2a); return F1a; }
                        else { double f; adaaF_even(midu, f, F1a, F2a); return F1a; }
                    }
                };

                double yAdaa = 0.0;
                double uprev1 = satU1_[c][b];
                double uprev2 = satU2_[c][b];
                if (std::abs(u - uprev2) > eps) {
                    double d1a = D1(u, uprev1);
                    double d1b = D1(uprev1, uprev2);
                    yAdaa = 2.0 * (d1a - d1b) / (u - uprev2);
                } else {
                    double ubar = (u + uprev2) * 0.5;
                    double delta = ubar - uprev1;
                    if (std::abs(delta) > eps) {
                        // F1(ubar)
                        double F1bar, F2bar, fbar;
                        if (hm == 0) adaaF_satur8(ubar, fbar, F1bar, F2bar);
                        else if (hm == 1) { double g=3.141592653589793/2.0; adaaF_sine(ubar, g, fbar, F1bar, F2bar); }
                        else adaaF_even(ubar, fbar, F1bar, F2bar);
                        // F2(uprev1)
                        double F1p, F2p, fp;
                        if (hm == 0) adaaF_satur8(uprev1, fp, F1p, F2p);
                        else if (hm == 1) { double g=3.141592653589793/2.0; adaaF_sine(uprev1, g, fp, F1p, F2p); }
                        else adaaF_even(uprev1, fp, F1p, F2p);
                        yAdaa = (2.0 / delta) * (F1bar + (F2p - F2bar) / delta);
                    } else {
                        double midu = (ubar + uprev1) * 0.5;
                        double fmid;
                        if (hm == 0) { double F1,F2; adaaF_satur8(midu, fmid, F1, F2); }
                        else if (hm == 1) { double F1,F2, g=3.141592653589793/2.0; adaaF_sine(midu, g, fmid, F1, F2); }
                        else { double F1,F2; adaaF_even(midu, fmid, F1, F2); }
                        yAdaa = fmid;
                    }
                }

                // de-normalization
                double yharm = 0.0;
                if (hm == 2) {
                    // even: DC block of Ehat*yAdaa
                    double val = EhatPrev * yAdaa;
                    // DC blocker 5Hz
                    const double Rdc = std::exp(-2.0 * kPi * 5.0 / fs);
                    double w = val;
                    double ydc = w - dcWprev_[c][b] + Rdc * dcYprev_[c][b];
                    dcWprev_[c][b] = w;
                    dcYprev_[c][b] = ydc;
                    double xprev = satPrevIn_[c][b];
                    yharm = xprev + Iint * muPrev * ydc;
                } else {
                    double yodd = (EhatPrev / gamma) * yAdaa;
                    double xprev = satPrevIn_[c][b];
                    yharm = xprev + Iint * muPrev * (yodd - xprev);
                }

                satOut[c] = yharm;

                // update history
                satU2_[c][b] = satU1_[c][b];
                satU1_[c][b] = u;
                satPrevIn_[c][b] = xin;
            }
            ehPrev_[b] = Ehat;
            muPrev_[b] = mu;

            // M/S width for wet
            double wL = satOut[0];
            double wR = satOut[1];
            msWidth(wL, wR, wwetv[b], wL, wR);

            // Dry band: z^-1 delay + width dry
            double dL = dryPrevIn_[0][b];
            double dR = dryPrevIn_[1][b];
            dryPrevIn_[0][b] = bandIn[0][b];
            dryPrevIn_[1][b] = bandIn[1][b];
            msWidth(dL, dR, wdryv[b], dL, dR);

            wetSumL += wL;
            wetSumR += wR;
            drySumL += dL;
            drySumR += dR;

            // telemetry gain reduction (comp gain in dB)
            gainReductionDb[b].store(static_cast<double>(GcompDb), std::memory_order_relaxed);
        }

        // Tone control on Wet_sum: two shelving via SVF
        // Low shelf 250Hz gain -3*tone dB, High shelf 9000Hz gain +3*tone dB
        // Implement as: out = in + (G-1)*LP(in) for low shelf; etc.
        const double gl = std::pow(10.0, (-3.0 * tonev) / 20.0);
        const double gh = std::pow(10.0, (3.0 * tonev) / 20.0);
        // low shelf
        {
            double lpL,hpL,apL; svfStep(wetSumL, 250.0, fs, toneLp_[0], lpL, hpL, apL);
            wetSumL = wetSumL + (gl - 1.0) * lpL;
            double lpR,hpR,apR; svfStep(wetSumR, 250.0, fs, toneLp_[1], lpR, hpR, apR);
            wetSumR = wetSumR + (gl - 1.0) * lpR;
        }
        // high shelf: need HP; use SVF hp
        {
            double lpL,hpL,apL; svfStep(wetSumL, 9000.0, fs, toneHp_[0], lpL, hpL, apL);
            wetSumL = wetSumL + (gh - 1.0) * hpL;
            double lpR,hpR,apR; svfStep(wetSumR, 9000.0, fs, toneHp_[1], lpR, hpR, apR);
            wetSumR = wetSumR + (gh - 1.0) * hpR;
        }

        // Auto-gain
        if (autoGainEnabled.load(std::memory_order_relaxed)) {
            const double tauAg = 0.400;
            const double alphaAg = 1.0 - std::exp(-1.0 / (tauAg * fs));
            agPdry_ = (1.0 - alphaAg) * agPdry_ + alphaAg * (drySumL*drySumL + drySumR*drySumR) * 0.5;
            agPwet_ = (1.0 - alphaAg) * agPwet_ + alphaAg * (wetSumL*wetSumL + wetSumR*wetSumR) * 0.5;
            double gauto = std::sqrt((agPdry_ + 1e-10) / (agPwet_ + 1e-10));
            gauto = clampd(gauto, std::pow(10.0, -18.0/20.0), std::pow(10.0, 18.0/20.0));
            const double alphaSm = 1.0 - std::exp(-1.0 / (0.050 * fs));
            agGainSmooth_ = (1.0 - alphaSm) * agGainSmooth_ + alphaSm * gauto;
            wetSumL *= agGainSmooth_;
            wetSumR *= agGainSmooth_;
            autoGainDb.store(20.0 * std::log10(agGainSmooth_), std::memory_order_relaxed);
        }

        // Final clipper
        int clipMode = finalClipperMode.load(std::memory_order_relaxed);
        double outL, outR;
        if (clipMode == 1) { // WetOnly
            // clip wet
            wetSumL = std::tanh(wetSumL / 2147483648.0) * 2147483648.0;
            wetSumR = std::tanh(wetSumR / 2147483648.0) * 2147483648.0;
            outL = (1.0 - mix) * drySumL + mix * wetSumL;
            outR = (1.0 - mix) * drySumR + mix * wetSumR;
        } else if (clipMode == 2) { // PostMix
            outL = (1.0 - mix) * drySumL + mix * wetSumL;
            outR = (1.0 - mix) * drySumR + mix * wetSumR;
            outL = std::tanh(outL / 2147483648.0) * 2147483648.0;
            outR = std::tanh(outR / 2147483648.0) * 2147483648.0;
        } else {
            outL = (1.0 - mix) * drySumL + mix * wetSumL;
            outR = (1.0 - mix) * drySumR + mix * wetSumR;
        }

        left[f] = outL;
        right[f] = outR;
    }
}


void HypeProcessor64::debugCrossover(double x, double fc1v, double fc2v, double &sumOut, double &dryOut) {
    // Use a temporary set of svf states (zero initial) for one sample.
    SvfState st[11];
    for (int i=0;i<11;i++){ st[i].s1=0; st[i].s2=0; }
    double fs = sampleRate_;
    double lp1,hp1,ap1,lp2,hp2,ap2,lp3,hp3,ap3;
    // Low
    svfStep(x, fc1v, fs, st[0], lp1, hp1, ap1);
    svfStep(lp1, fc1v, fs, st[1], lp2, hp2, ap2);
    svfStep(lp2, fc2v, fs, st[2], lp3, hp3, ap3);
    double low = ap3;
    // MH
    svfStep(x, fc1v, fs, st[3], lp1, hp1, ap1);
    svfStep(hp1, fc1v, fs, st[4], lp2, hp2, ap2);
    double mh = hp2;
    // Mid
    svfStep(mh, fc2v, fs, st[5], lp1, hp1, ap1);
    svfStep(lp1, fc2v, fs, st[6], lp2, hp2, ap2);
    double mid = lp2;
    // High
    svfStep(mh, fc2v, fs, st[7], lp1, hp1, ap1);
    svfStep(hp1, fc2v, fs, st[8], lp2, hp2, ap2);
    double high = hp2;
    // Dry aligned
    svfStep(x, fc1v, fs, st[9], lp1, hp1, ap1);
    svfStep(ap1, fc2v, fs, st[10], lp2, hp2, ap2);
    double dryA = ap2;
    sumOut = low + mid + high;
    dryOut = dryA;
}
