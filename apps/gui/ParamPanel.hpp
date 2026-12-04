#pragma once
// Seçili filtrenin ParamSpec listesinden ayar arayüzünü otomatik üretir:
//   Real / Int → kaydırıcı + sayı kutusu,  Bool → onay kutusu,  Choice → açılır liste.
// Yeni bir filtre eklendiğinde bu sınıfa dokunmak gerekmez.

#include <imglib/Filter.hpp>

#include <QWidget>

#include <functional>
#include <string>
#include <vector>

class QFormLayout;
class QLabel;

class ParamPanel : public QWidget {
    Q_OBJECT

public:
    explicit ParamPanel(QWidget* parent = nullptr);

    // nullptr → panel boşalır.
    void setFilter(const imglib::Filter* filter);
    [[nodiscard]] imglib::Params params() const;
    // Verilen anahtarların değerlerini yerleştirir (diğerleri olduğu gibi kalır).
    void setParams(const imglib::Params& values);
    void resetToDefaults();

signals:
    void paramsChanged();

private:
    struct Editor {
        std::string key;
        double def;
        std::function<double()> get;
        std::function<void(double)> set;
    };

    void addEditor(const imglib::ParamSpec& spec);

    QFormLayout* form_ = nullptr;
    QLabel* empty_ = nullptr;
    std::vector<Editor> editors_;
};
