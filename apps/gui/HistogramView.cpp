#include "HistogramView.hpp"

#include "Theme.hpp"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

HistogramData HistogramData::of(const imglib::Image& image) {
    HistogramData d;
    if (image.empty()) return d;
    d.pixels = static_cast<std::uint64_t>(image.width()) * static_cast<std::uint64_t>(image.height());
    if (image.channels() <= 2) { // gri (+ alfa)
        d.channels = 1;
        d.rgb[0] = imglib::ops::histogram(image, 0);
        d.luma = d.rgb[0];
    } else {
        d.channels = 3;
        for (int c = 0; c < 3; ++c) d.rgb[static_cast<std::size_t>(c)] = imglib::ops::histogram(image, c);
        d.luma = imglib::ops::lumaHistogram(image);
    }
    return d;
}

ToneStats toneStats(const imglib::Histogram& h) {
    ToneStats s;
    double n = 0.0;
    double sum = 0.0;
    for (int v = 0; v < 256; ++v) {
        const double count = h[static_cast<std::size_t>(v)];
        n += count;
        sum += count * v;
    }
    if (n == 0.0) return s;
    s.mean = sum / n;
    double var = 0.0;
    for (int v = 0; v < 256; ++v) var += h[static_cast<std::size_t>(v)] * (v - s.mean) * (v - s.mean);
    s.stddev = std::sqrt(var / n);
    s.min = static_cast<int>(std::find_if(h.begin(), h.end(), [](std::uint32_t c) { return c > 0; }) - h.begin());
    s.max = 255 - static_cast<int>(std::find_if(h.rbegin(), h.rend(), [](std::uint32_t c) { return c > 0; }) - h.rbegin());
    return s;
}

namespace {

struct Series {
    const imglib::Histogram* h;
    QColor color;
    bool filled;
};

// Renkler: tasarımın "Renkler" panosu (kanallar ekran karışımıyla üst üste biner).
const QColor kRed(0xff, 0x4d, 0x4d, 166);
const QColor kGreen(0x2f, 0xd2, 0x7a, 153);
const QColor kBlue(0x3d, 0x8b, 0xff, 191);
const QColor kLumaFill(0xd9, 0xd9, 0xd9, 140);
const QColor kLumaSwatch(0x9a, 0x9a, 0x9a);

std::vector<Series> seriesFor(const HistogramData& result, const HistogramData& input, bool rgb) {
    if (rgb) return {{&result.rgb[0], kRed, true}, {&result.rgb[1], kGreen, true}, {&result.rgb[2], kBlue, true}};
    std::vector<Series> out{{&result.luma, kLumaFill, true}};
    if (!input.empty()) out.push_back({&input.luma, QColor::fromRgba(theme::kInputLine), false});
    return out;
}

struct Scale {
    double cap = 1.0;    // doğrusal ölçekte tam yükseklik
    double logTop = 1.0; // logaritmik ölçekte tam yükseklik
    bool clipped = false;
};

Scale scaleFor(const std::vector<Series>& series, bool log) {
    std::vector<std::uint32_t> counts;
    counts.reserve(series.size() * 256);
    for (const Series& s : series)
        for (std::uint32_t c : *s.h)
            if (c > 0) counts.push_back(c);
    Scale sc;
    if (counts.empty()) return sc;
    const auto p95 = counts.begin() + static_cast<std::ptrdiff_t>(counts.size() * 95 / 100);
    std::nth_element(counts.begin(), p95, counts.end());
    const double high = *std::max_element(counts.begin(), counts.end());
    sc.cap = std::min(static_cast<double>(*p95) * 2.2, high);
    sc.logTop = std::log1p(high);
    sc.clipped = !log && high > sc.cap;
    return sc;
}

} // namespace

HistogramView::HistogramView(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(kPlotHeight); // boşken yalnızca çizim alanı
}

void HistogramView::setData(HistogramData result, HistogramData input) {
    result_ = std::move(result);
    input_ = std::move(input);
    setFixedHeight(result_.empty() ? kPlotHeight : kFullHeight);
    update();
}

void HistogramView::setMode(Mode mode) {
    mode_ = mode;
    update();
}

void HistogramView::setLogScale(bool on) {
    log_ = on;
    update();
}

bool HistogramView::peaksClipped() const {
    return !result_.empty() && scaleFor(seriesFor(result_, input_, showsRgb()), log_).clipped;
}

void HistogramView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF plot(0, 0, width(), kPlotHeight);
    QPainterPath frame;
    frame.addRoundedRect(plot, 6, 6);
    p.fillPath(frame, QColor::fromRgba(theme::kField));

    if (result_.empty()) {
        p.setPen(QColor::fromRgba(theme::kFaint));
        p.drawText(plot, Qt::AlignCenter, tr("Görüntü yok"));
        return;
    }

    const bool rgb = showsRgb();
    const std::vector<Series> series = seriesFor(result_, input_, rgb);
    const Scale sc = scaleFor(series, log_);
    const double usable = plot.height() * 0.96;
    const auto yOf = [&](std::uint32_t count) {
        const double t = log_ ? std::log1p(static_cast<double>(count)) / sc.logTop : count / sc.cap;
        return plot.bottom() - usable * std::min(1.0, t);
    };

    p.save();
    p.setClipPath(frame);
    // Izgara: 64'lük aralıklarla dikey çizgiler
    p.setPen(QPen(QColor(0x2a, 0x2a, 0x2a), 1.0));
    for (int v = 64; v < 256; v += 64) {
        const double x = std::round(plot.width() * v / 256.0) + 0.5;
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }
    const double bin = plot.width() / 256.0;
    for (const Series& s : series) {
        QPainterPath path;
        if (s.filled) path.moveTo(plot.left(), plot.bottom());
        for (int v = 0; v < 256; ++v) { // her kutu için yatay basamak
            const double y = yOf((*s.h)[static_cast<std::size_t>(v)]);
            if (!s.filled && v == 0)
                path.moveTo(plot.left(), y);
            else
                path.lineTo(plot.left() + v * bin, y);
            path.lineTo(plot.left() + (v + 1) * bin, y);
        }
        if (s.filled) {
            path.lineTo(plot.right(), plot.bottom());
            path.closeSubpath();
            p.setCompositionMode(rgb ? QPainter::CompositionMode_Screen : QPainter::CompositionMode_SourceOver);
            p.setPen(Qt::NoPen);
            p.setBrush(s.color);
        } else {
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setPen(QPen(s.color, 1.5));
            p.setBrush(Qt::NoBrush);
        }
        p.drawPath(path);
    }
    p.restore();

    // Eksen yazıları
    QFont small = font();
    small.setPixelSize(12);
    p.setFont(small);
    p.setPen(QColor::fromRgba(theme::kFaint));
    const QRectF axis(0, kPlotHeight + 4, width(), 16);
    p.drawText(axis, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("0"));
    p.drawText(axis, Qt::AlignHCenter | Qt::AlignVCenter, QStringLiteral("128"));
    p.drawText(axis, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("255"));

    // Açıklama
    const QRectF legend(0, axis.bottom() + 6, width(), 16);
    const QFontMetricsF fm(small);
    double x = 0.0;
    const auto entry = [&](const QColor& color, bool line, const QString& text) {
        const double cy = legend.center().y();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(color.red(), color.green(), color.blue()));
        if (line) {
            p.drawRect(QRectF(x, cy - 1.0, 14.0, 2.0));
            x += 14.0;
        } else {
            p.drawRoundedRect(QRectF(x, cy - 5.0, 10.0, 10.0), 2.0, 2.0);
            x += 10.0;
        }
        x += 6.0;
        p.setPen(QColor::fromRgba(theme::kMuted));
        const double w = fm.horizontalAdvance(text);
        p.drawText(QRectF(x, legend.top(), w + 1.0, legend.height()), Qt::AlignLeft | Qt::AlignVCenter, text);
        x += w + 14.0;
    };
    if (rgb) {
        entry(kRed, false, tr("kırmızı"));
        entry(kGreen, false, tr("yeşil"));
        entry(kBlue, false, tr("mavi"));
    } else {
        entry(kLumaSwatch, false, tr("sonuç"));
        if (!input_.empty()) entry(QColor::fromRgba(theme::kInputLine), true, tr("girdi"));
    }
    if (sc.clipped) {
        p.setPen(QColor::fromRgba(theme::kMuted));
        p.drawText(legend, Qt::AlignRight | Qt::AlignVCenter, tr("tepeler kırpıldı"));
    }
}
