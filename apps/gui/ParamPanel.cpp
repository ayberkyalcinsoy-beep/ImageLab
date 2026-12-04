#include "ParamPanel.hpp"

#include "QtBridge.hpp"
#include "Widgets.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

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

// Ad üstte, bileşen altta (açılır liste, ızgara).
QWidget* stacked(const QString& label, QWidget* field, QLabel** nameOut = nullptr) {
    auto* block = new QWidget;
    auto* v = new QVBoxLayout(block);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    auto* name = new QLabel(label);
    v->addWidget(name);
    v->addWidget(field);
    if (nameOut != nullptr) *nameOut = name;
    return block;
}

} // namespace

ParamPanel::ParamPanel(QWidget* parent) : QWidget(parent) {
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(0);
    empty_ = new QLabel(tr("Bu filtrenin ayarı yok."));
    empty_->setProperty("role", "muted");
    layout_->addWidget(empty_);
    setFilter(nullptr);
}

void ParamPanel::setFilter(const imglib::Filter* filter) {
    const QSignalBlocker blocker(this); // kurulurken varsayılanları yerleştirmek "değişiklik" sayılmaz
    editors_.clear();
    grids_.clear();
    delete body_; // hemen: eski kutular bir an bile bulunmasın
    body_ = new QWidget;
    rows_ = new QVBoxLayout(body_);
    rows_->setContentsMargins(0, 0, 0, 0);
    rows_->setSpacing(12);
    layout_->insertWidget(0, body_);
    if (filter != nullptr)
        for (const imglib::ParamSpec& spec : filter->params()) addEditor(spec);
    body_->setVisible(!editors_.empty());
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

QAbstractSpinBox* ParamPanel::makeSpinBox(const imglib::ParamSpec& spec, std::function<double()>& get,
                                          std::function<void(double)>& set, std::function<void(double)> onChange) {
    QAbstractSpinBox* box = nullptr;
    if (spec.kind == imglib::ParamKind::Int) {
        auto* spin = new QSpinBox;
        spin->setRange(static_cast<int>(spec.min), static_cast<int>(spec.max));
        get = [spin] { return static_cast<double>(spin->value()); };
        set = [spin](double v) { spin->setValue(static_cast<int>(std::lround(v))); };
        connect(spin, &QSpinBox::valueChanged, this, [onChange = std::move(onChange)](int v) { onChange(v); });
        box = spin;
    } else {
        auto* spin = new QDoubleSpinBox;
        spin->setRange(spec.min, spec.max);
        spin->setSingleStep(spec.step);
        spin->setDecimals(decimalsFor(spec.step));
        get = [spin] { return spin->value(); };
        set = [spin](double v) { spin->setValue(v); };
        connect(spin, &QDoubleSpinBox::valueChanged, this, std::move(onChange));
        box = spin;
    }
    box->setButtonSymbols(QAbstractSpinBox::NoButtons); // değer yazılır, ok tuşları ya da kaydırıcıyla değişir
    box->setAccessibleName(bridge::text(spec.label));
    WheelGuard::install(box);
    return box;
}

void ParamPanel::addEditor(const imglib::ParamSpec& spec) {
    const QString label = bridge::text(spec.label);
    const QString tip = tr("Tarif / komut satırı anahtarı: %1").arg(bridge::text(spec.key));

    switch (spec.kind) {
    case imglib::ParamKind::Real:
    case imglib::ParamKind::Int:
        if (spec.grid.empty())
            addNumberEditor(spec, tip);
        else
            addGridEditor(spec);
        break;
    case imglib::ParamKind::Bool: {
        auto* check = new QCheckBox(label);
        check->setChecked(spec.def != 0.0);
        check->setToolTip(tip);
        connect(check, &QCheckBox::toggled, this, [this] { emit paramsChanged(); });
        rows_->addWidget(check);
        editors_.push_back({spec.key, spec.def, [check] { return check->isChecked() ? 1.0 : 0.0; },
                            [check](double v) { check->setChecked(v != 0.0); }});
        break;
    }
    case imglib::ParamKind::Choice: {
        auto* combo = new QComboBox;
        for (const std::string& c : spec.choices) combo->addItem(bridge::text(c));
        combo->setCurrentIndex(static_cast<int>(spec.def));
        WheelGuard::install(combo);
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { emit paramsChanged(); });
        QLabel* name = nullptr;
        QWidget* block = stacked(label, combo, &name);
        name->setBuddy(combo);
        block->setToolTip(tip);
        rows_->addWidget(block);
        editors_.push_back({spec.key, spec.def, [combo] { return static_cast<double>(combo->currentIndex()); },
                            [combo](double v) { combo->setCurrentIndex(static_cast<int>(v)); }});
        break;
    }
    }
}

void ParamPanel::addNumberEditor(const imglib::ParamSpec& spec, const QString& tip) {
    const double min = spec.min;
    const double step = spec.step;
    auto* slider = new ParamSlider;
    const int steps = std::max(1, static_cast<int>(std::lround((spec.max - spec.min) / step)));
    slider->setRange(0, steps);
    slider->setPageStep(std::max(1, steps / 10));
    if (spec.min < 0.0 && spec.max > 0.0) slider->setOrigin(static_cast<int>(std::lround(-spec.min / step))); // sıfırdan
    slider->setAccessibleName(bridge::text(spec.label));
    WheelGuard::install(slider);

    // Kutu → kaydırıcı eşlemesi; kaydırıcıyı oynatmak yeniden kutuya dönmesin diye sinyali susturulur.
    std::function<double()> get;
    std::function<void(double)> setBox;
    QAbstractSpinBox* box = makeSpinBox(spec, get, setBox, [this, slider, min, step](double v) {
        const QSignalBlocker b(slider);
        slider->setValue(static_cast<int>(std::lround((v - min) / step)));
        emit paramsChanged();
    });
    box->setAlignment(Qt::AlignRight);
    box->setFixedWidth(68);
    connect(slider, &QSlider::valueChanged, this, [this, setBox, min, step, box](int i) {
        const QSignalBlocker b(box);
        setBox(min + i * step);
        emit paramsChanged();
    });

    auto* block = new QWidget;
    auto* v = new QVBoxLayout(block);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    auto* name = new QLabel(bridge::text(spec.label));
    name->setBuddy(box);
    top->addWidget(name, 1);
    top->addWidget(box);
    v->addLayout(top);
    v->addWidget(slider);
    block->setToolTip(tip);
    rows_->addWidget(block);

    const auto set = [setBox, slider, min, step](double value) {
        setBox(value);
        const QSignalBlocker b(slider);
        slider->setValue(static_cast<int>(std::lround((value - min) / step)));
    };
    set(spec.def);
    editors_.push_back({spec.key, spec.def, get, set});
}

void ParamPanel::addGridEditor(const imglib::ParamSpec& spec) {
    // Aynı ızgaranın ilk parametresi tabloyu kurar; tablonun adı ızgaranın adıdır.
    QGridLayout*& grid = grids_[spec.grid];
    if (grid == nullptr) {
        auto* table = new QWidget;
        table->setObjectName(QStringLiteral("grid_") + bridge::text(spec.grid));
        grid = new QGridLayout(table);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        rows_->addWidget(stacked(bridge::text(spec.grid), table));
    }
    std::function<double()> get;
    std::function<void(double)> set;
    QAbstractSpinBox* box = makeSpinBox(spec, get, set, [this](double) { emit paramsChanged(); });
    box->setObjectName(bridge::text(spec.key));
    box->setToolTip(tr("%1 — tarif / komut satırı anahtarı: %2").arg(bridge::text(spec.label), bridge::text(spec.key)));
    box->setAlignment(Qt::AlignCenter);
    box->setMinimumWidth(52);
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    grid->addWidget(box, spec.row, spec.column);
    set(spec.def);
    editors_.push_back({spec.key, spec.def, get, set});
}
