#include "ParamPanel.hpp"

#include "QtBridge.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

// Adım değerinden gösterilecek ondalık basamak sayısı: 1 → 0, 0.1 → 1, 0.05 → 2
int decimalsFor(double step) {
    int decimals = 0;
    double s = step;
    while (decimals < 4 && std::abs(s - std::round(s)) > 1e-9) {
        s *= 10.0;
        ++decimals;
    }
    return decimals;
}

} // namespace

ParamPanel::ParamPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    form_ = new QFormLayout;
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(form_);
    empty_ = new QLabel(tr("Bu filtrenin ayarı yok."));
    empty_->setStyleSheet("color: gray;");
    layout->addWidget(empty_);
    setFilter(nullptr);
}

void ParamPanel::setFilter(const imglib::Filter* filter) {
    const QSignalBlocker blocker(this); // kurulurken varsayılanları yerleştirmek "değişiklik" sayılmaz
    while (form_->rowCount() > 0) form_->removeRow(0); // satır widget'larını da siler
    editors_.clear();
    if (filter != nullptr)
        for (const imglib::ParamSpec& spec : filter->params()) addEditor(spec);
    empty_->setVisible(filter != nullptr && editors_.empty());
}

imglib::Params ParamPanel::params() const {
    imglib::Params out;
    for (const Editor& e : editors_) out.emplace(e.key, e.get());
    return out;
}

void ParamPanel::setParams(const imglib::Params& values) {
    {
        const QSignalBlocker blocker(this);
        for (const Editor& e : editors_)
            if (const auto it = values.find(e.key); it != values.end()) e.set(it->second);
    }
    emit paramsChanged();
}

void ParamPanel::resetToDefaults() {
    {
        const QSignalBlocker blocker(this); // tek tek değil, en sonda bir kez haber ver
        for (const Editor& e : editors_) e.set(e.def);
    }
    emit paramsChanged();
}

void ParamPanel::addEditor(const imglib::ParamSpec& spec) {
    const QString label = bridge::text(spec.label);
    const QString tip = tr("Tarif / komut satırı anahtarı: %1").arg(bridge::text(spec.key));

    switch (spec.kind) {
    case imglib::ParamKind::Real:
    case imglib::ParamKind::Int: {
        const bool isInt = spec.kind == imglib::ParamKind::Int;
        const double min = spec.min;
        const double step = spec.step;
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto* slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, std::max(1, static_cast<int>(std::lround((spec.max - spec.min) / step))));
        h->addWidget(slider, 1);

        QAbstractSpinBox* box = nullptr;
        std::function<double()> get;
        std::function<void(double)> setBox;
        if (isInt) {
            auto* spin = new QSpinBox;
            spin->setRange(static_cast<int>(spec.min), static_cast<int>(spec.max));
            get = [spin] { return static_cast<double>(spin->value()); };
            setBox = [spin](double v) { spin->setValue(static_cast<int>(std::lround(v))); };
            connect(spin, &QSpinBox::valueChanged, this, [this, slider, min, step](int v) {
                const QSignalBlocker b(slider);
                slider->setValue(static_cast<int>(std::lround((v - min) / step)));
                emit paramsChanged();
            });
            box = spin;
        } else {
            auto* spin = new QDoubleSpinBox;
            spin->setRange(spec.min, spec.max);
            spin->setSingleStep(step);
            spin->setDecimals(decimalsFor(step));
            get = [spin] { return spin->value(); };
            setBox = [spin](double v) { spin->setValue(v); };
            connect(spin, &QDoubleSpinBox::valueChanged, this, [this, slider, min, step](double v) {
                const QSignalBlocker b(slider);
                slider->setValue(static_cast<int>(std::lround((v - min) / step)));
                emit paramsChanged();
            });
            box = spin;
        }
        box->setMinimumWidth(80);
        h->addWidget(box);
        connect(slider, &QSlider::valueChanged, this, [this, setBox, min, step, box](int i) {
            const QSignalBlocker b(box);
            setBox(min + i * step);
            emit paramsChanged();
        });

        const auto set = [setBox, slider, min, step](double v) {
            setBox(v);
            const QSignalBlocker b(slider);
            slider->setValue(static_cast<int>(std::lround((v - min) / step)));
        };
        set(spec.def);
        row->setToolTip(tip);
        form_->addRow(label, row);
        editors_.push_back({spec.key, spec.def, get, set});
        break;
    }
    case imglib::ParamKind::Bool: {
        auto* check = new QCheckBox;
        check->setChecked(spec.def != 0.0);
        check->setToolTip(tip);
        connect(check, &QCheckBox::toggled, this, [this] { emit paramsChanged(); });
        form_->addRow(label, check);
        editors_.push_back({spec.key, spec.def, [check] { return check->isChecked() ? 1.0 : 0.0; },
                            [check](double v) { check->setChecked(v != 0.0); }});
        break;
    }
    case imglib::ParamKind::Choice: {
        auto* combo = new QComboBox;
        for (const std::string& c : spec.choices) combo->addItem(bridge::text(c));
        combo->setCurrentIndex(static_cast<int>(spec.def));
        combo->setToolTip(tip);
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { emit paramsChanged(); });
        form_->addRow(label, combo);
        editors_.push_back({spec.key, spec.def, [combo] { return static_cast<double>(combo->currentIndex()); },
                            [combo](double v) { combo->setCurrentIndex(static_cast<int>(v)); }});
        break;
    }
    }
}
