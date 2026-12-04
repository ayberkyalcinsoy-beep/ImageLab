#pragma once
// Histogram çizimi (QPainter). Sonucun histogramı dolu alan, girdininki ince çizgi olarak üst üste
// çizilir: filtrenin tonları nasıl taşıdığı bir bakışta görülür (ör. eşitleme histogramı yayar).
// RGB kipinde sonucun üç kanalı "ekran" karışımıyla üst üste çizilir (örtüşen yerler açılır).
//
// Ölçek: tek bir dev tepe (ör. düz siyah arka plan) geri kalanını ezmesin diye üst sınır, sıfır olmayan
// kutuların %95'lik değerinin 2,2 katıdır; daha uzun tepeler kırpılır ve açıklamada "tepeler kırpıldı"
// yazar. Logaritmik ölçekte kırpma yoktur.

#include <imglib/Image.hpp>
#include <imglib/ops/histogram.hpp>

#include <QWidget>

#include <array>
#include <cstdint>

struct HistogramData {
    int channels = 0;                       // 0: görüntü yok · 1: gri · 3: renkli (alfa yok sayılır)
    std::array<imglib::Histogram, 3> rgb{}; // gri görüntüde yalnızca [0]
    imglib::Histogram luma{};               // parlaklık (gri görüntüde rgb[0] ile aynı)
    std::uint64_t pixels = 0;

    [[nodiscard]] static HistogramData of(const imglib::Image& image);
    [[nodiscard]] bool empty() const noexcept { return channels == 0; }
};

struct ToneStats {
    double mean = 0.0;
    double stddev = 0.0;
    int min = 0;
    int max = 0;
};
[[nodiscard]] ToneStats toneStats(const imglib::Histogram& h); // boş histogram → sıfırlar

class HistogramView : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Luma, Rgb };
    static constexpr int kPlotHeight = 96;                         // çizim alanı
    static constexpr int kFullHeight = kPlotHeight + 4 + 16 + 6 + 16; // + eksen yazıları + açıklama

    explicit HistogramView(QWidget* parent = nullptr);

    void setData(HistogramData result, HistogramData input);
    void setMode(Mode mode);
    void setLogScale(bool on);
    [[nodiscard]] const HistogramData& result() const noexcept { return result_; }
    [[nodiscard]] const HistogramData& input() const noexcept { return input_; }
    [[nodiscard]] Mode mode() const noexcept { return mode_; }
    [[nodiscard]] bool logScale() const noexcept { return log_; }
    [[nodiscard]] bool peaksClipped() const; // en az bir tepe ölçeğin üstünde kaldı

    [[nodiscard]] QSize sizeHint() const override { return {280, height()}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {160, height()}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] bool showsRgb() const noexcept { return mode_ == Mode::Rgb && result_.channels == 3; }

    HistogramData result_;
    HistogramData input_;
    Mode mode_ = Mode::Luma;
    bool log_ = false;
};
