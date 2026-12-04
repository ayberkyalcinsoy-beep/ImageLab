#pragma once
// Seçili filtrenin ParamSpec listesinden ayar arayüzünü otomatik üretir:
//   Real / Int → ad ve sayı kutusu, altında kaydırıcı (aralık sıfırı içeriyorsa sıfırdan iki yana dolar)
//   Bool → onay kutusu,  Choice → açılır liste
//   Izgara ipucu olan sayılar (ParamSpec::grid) → tek tabloda küçük kutular (ör. 3×3 çekirdek)
// Yeni bir filtre eklendiğinde bu sınıfa dokunmak gerekmez. Panel kaydırılırken odakta olmayan
// kutular ve kaydırıcılar tekerlekle değişmez (WheelGuard).

#include <imglib/Filter.hpp>

#include <QWidget>

#include <functional>
#include <map>
#include <string>
#include <vector>

class QAbstractSpinBox;
class QGridLayout;
class QLabel;
class QVBoxLayout;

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
    void addNumberEditor(const imglib::ParamSpec& spec, const QString& tip);
    void addGridEditor(const imglib::ParamSpec& spec);
    // Sayı kutusu (Int → QSpinBox, Real → QDoubleSpinBox); değişince onChange çağrılır.
    QAbstractSpinBox* makeSpinBox(const imglib::ParamSpec& spec, std::function<double()>& get,
                                  std::function<void(double)>& set, std::function<void(double)> onChange);

    QVBoxLayout* layout_ = nullptr;
    QWidget* body_ = nullptr;     // seçili filtrenin satırları (filtre değişince silinir)
    QVBoxLayout* rows_ = nullptr;
    QLabel* empty_ = nullptr;
    std::vector<Editor> editors_;
    std::map<std::string, QGridLayout*> grids_; // ızgara adı → tablo (setFilter'da sıfırlanır)
};
