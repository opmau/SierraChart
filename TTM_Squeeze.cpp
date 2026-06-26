#include "sierrachart.h"

// ============================================================================
//  TTM Squeeze  -  Sierra Chart ACSIL study (C++)
//
//  Ported from the Zorro lite-C study TTM_Squeeze.c (John Carter's TTM Squeeze).
//
//  Drawn in its own pane as:
//    * a 4-colour momentum histogram (linear-regression momentum), and
//    * squeeze dots on the zero line:
//         RED   dot = squeeze ON  (Bollinger Bands inside the Keltner Channel,
//                                  i.e. low volatility / coiling),
//         GREEN dot = squeeze OFF (bands expand outside Keltner = "fired").
//
//  Everything (Bollinger, Keltner/ATR, momentum, linear regression) is computed
//  inline so the logic is explicit and dependency-free. Illustrative demo.
// ============================================================================

SCDLLName("TTM Squeeze - Portfolio Sample")

SCSFExport scsf_TTMSqueeze(SCStudyInterfaceRef sc)
{
    SCSubgraphRef Mom     = sc.Subgraph[0];   // momentum histogram
    SCSubgraphRef Squeeze = sc.Subgraph[1];   // on/off dots at zero
    SCSubgraphRef ValWork = sc.Subgraph[2];   // scratch: momentum source series

    SCInputRef InBBLen  = sc.Input[0];
    SCInputRef InBBmult = sc.Input[1];
    SCInputRef InKCLen  = sc.Input[2];
    SCInputRef InKCmult = sc.Input[3];
    SCInputRef InMomLen = sc.Input[4];

    if (sc.SetDefaults)
    {
        sc.GraphName        = "TTM Squeeze (sample)";
        sc.StudyDescription = "TTM Squeeze ported from Zorro: momentum histogram + squeeze dots.";
        sc.GraphRegion      = 1;     // separate pane below price
        sc.AutoLoop         = 1;     // called once per bar with sc.Index set
        sc.ValueFormat      = 3;

        Mom.Name         = "Momentum";
        Mom.DrawStyle    = DRAWSTYLE_BAR;
        Mom.LineWidth    = 3;
        Mom.PrimaryColor = RGB(0, 200, 0);
        Mom.DrawZeros    = 1;

        Squeeze.Name         = "Squeeze";
        Squeeze.DrawStyle    = DRAWSTYLE_POINT;
        Squeeze.LineWidth    = 4;
        Squeeze.PrimaryColor = RGB(255, 0, 0);
        Squeeze.DrawZeros    = 1;

        ValWork.Name      = "val";
        ValWork.DrawStyle = DRAWSTYLE_IGNORE;   // hidden working buffer

        InBBLen.Name  = "Bollinger Length";   InBBLen.SetInt(20);   InBBLen.SetIntLimits(2, 500);
        InBBmult.Name = "Bollinger StdDev";   InBBmult.SetFloat(2.0f);
        InKCLen.Name  = "Keltner Length";     InKCLen.SetInt(20);   InKCLen.SetIntLimits(2, 500);
        InKCmult.Name = "Keltner Multiplier"; InKCmult.SetFloat(1.5f);
        InMomLen.Name = "Momentum Length";    InMomLen.SetInt(20);  InMomLen.SetIntLimits(2, 500);
        return;
    }

    const int i      = sc.Index;
    const int bbLen  = InBBLen.GetInt();
    const int kcLen  = InKCLen.GetInt();
    const int momLen = InMomLen.GetInt();

    int need = bbLen;
    if (kcLen  > need) need = kcLen;
    if (momLen > need) need = momLen;
    if (i < need + 1) { Mom[i] = 0; Squeeze[i] = 0; ValWork[i] = 0; return; }

    // --- Bollinger Bands: SMA(close) +/- mult * stddev ---
    float midBB = 0.0f;
    for (int k = 0; k < bbLen; k++) midBB += sc.Close[i - k];
    midBB /= bbLen;
    float variance = 0.0f;
    for (int k = 0; k < bbLen; k++) { float d = sc.Close[i - k] - midBB; variance += d * d; }
    float sd = sqrt(variance / bbLen);
    float upperBB = midBB + InBBmult.GetFloat() * sd;
    float lowerBB = midBB - InBBmult.GetFloat() * sd;

    // --- Keltner Channel: SMA(close) +/- mult * ATR ---
    float midKC = 0.0f;
    for (int k = 0; k < kcLen; k++) midKC += sc.Close[i - k];
    midKC /= kcLen;
    float atr = 0.0f;
    for (int k = 0; k < kcLen; k++)
    {
        int j = i - k;
        float tr = sc.High[j] - sc.Low[j];
        float th = fabs(sc.High[j] - sc.Close[j - 1]);
        float tl = fabs(sc.Low[j]  - sc.Close[j - 1]);
        if (th > tr) tr = th;
        if (tl > tr) tr = tl;
        atr += tr;
    }
    atr /= kcLen;
    float upperKC = midKC + InKCmult.GetFloat() * atr;
    float lowerKC = midKC - InKCmult.GetFloat() * atr;

    // --- Squeeze on/off: Bollinger inside Keltner == ON ---
    int squeezeOn = (lowerBB > lowerKC && upperBB < upperKC) ? 1 : 0;
    Squeeze[i] = 0.0f;  // dot sits on the zero line
    Squeeze.DataColor[i] = squeezeOn ? RGB(255, 0, 0) : RGB(0, 180, 0);

    // --- Momentum source: close - ((HH+LL)/2 + SMA(close)) / 2  over momLen ---
    float hh = sc.High[i], ll = sc.Low[i], smaC = 0.0f;
    for (int k = 0; k < momLen; k++)
    {
        int j = i - k;
        if (sc.High[j] > hh) hh = sc.High[j];
        if (sc.Low[j]  < ll) ll = sc.Low[j];
        smaC += sc.Close[j];
    }
    smaC /= momLen;
    float base = ((hh + ll) / 2.0f + smaC) / 2.0f;
    ValWork[i] = sc.Close[i] - base;

    // --- Momentum = endpoint value of a linear regression of ValWork ---
    float sx = 0, sy = 0, sxy = 0, sxx = 0;
    for (int k = 0; k < momLen; k++)
    {
        float xk = (float)k;
        float yk = ValWork[i - (momLen - 1) + k];
        sx += xk; sy += yk; sxy += xk * yk; sxx += xk * xk;
    }
    float denom = momLen * sxx - sx * sx;
    float slope = (denom != 0.0f) ? (momLen * sxy - sx * sy) / denom : 0.0f;
    float intercept = (sy - slope * sx) / momLen;
    float mom = intercept + slope * (momLen - 1);
    Mom[i] = mom;

    // --- 4-colour histogram (rising/falling on each side of zero) ---
    float prev = Mom[i - 1];
    if (mom >= 0.0f)
        Mom.DataColor[i] = (mom >= prev) ? RGB(0, 255, 255) : RGB(0, 120, 200);
    else
        Mom.DataColor[i] = (mom <= prev) ? RGB(255, 0, 0)   : RGB(160, 0, 0);
}
