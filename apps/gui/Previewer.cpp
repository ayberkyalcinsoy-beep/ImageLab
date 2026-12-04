#include "Previewer.hpp"

#include <QtConcurrent/QtConcurrentRun>

#include <chrono>
#include <exception>
#include <utility>

Previewer::Previewer(QObject* parent) : QObject(parent) {}

Previewer::~Previewer() {
    pending_.reset();
    if (running_ != nullptr) running_->waitForFinished();
}

PreviewResult Previewer::compute(PreviewRequest request) {
    PreviewResult result;
    try {
        const auto start = std::chrono::steady_clock::now();
        imglib::FilterOutput out = request.filter->run(*request.input, request.params);
        result.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        result.histogram = HistogramData::of(out.image);
        result.image = std::make_shared<const imglib::Image>(std::move(out.image));
        result.message = std::move(out.message);
    } catch (const std::exception& e) {
        result.error = e.what();
    } catch (...) {
        result.error = "bilinmeyen hata";
    }
    result.request = std::move(request);
    return result;
}

quint64 Previewer::request(const imglib::Filter* filter, imglib::Params params,
                           std::shared_ptr<const imglib::Image> input) {
    PreviewRequest r{filter, std::move(params), std::move(input), ++serial_};
    const quint64 serial = r.serial;
    if (running_ != nullptr && running_->isRunning())
        pending_ = std::move(r);
    else
        start(std::move(r));
    return serial;
}

PreviewResult Previewer::computeNow(const imglib::Filter* filter, imglib::Params params,
                                    std::shared_ptr<const imglib::Image> input) {
    pending_.reset();
    if (running_ != nullptr) {
        running_->waitForFinished();
        if (runningRequest_.filter == filter && runningRequest_.input == input && runningRequest_.params == params)
            return running_->result(); // aynı iş zaten bitti: ikinci kez hesaplama
    }
    return compute({filter, std::move(params), std::move(input), ++serial_});
}

bool Previewer::isBusy() const {
    return pending_.has_value() || (running_ != nullptr && running_->isRunning());
}

void Previewer::start(PreviewRequest request) {
    auto* watcher = new QFutureWatcher<PreviewResult>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const PreviewResult result = watcher->result(); // iş bitti: beklemez
        watcher->deleteLater();
        if (watcher == running_) { // eski izleyicilerin olayı durumu değiştirmez
            running_ = nullptr;
            if (pending_) {
                PreviewRequest next = std::move(*pending_);
                pending_.reset();
                start(std::move(next));
            } else {
                setBusy(false);
            }
        }
        emit finished(result);
    });
    running_ = watcher;
    runningRequest_ = request;
    watcher->setFuture(QtConcurrent::run(&Previewer::compute, std::move(request)));
    setBusy(true);
}

void Previewer::setBusy(bool busy) {
    if (busy_ == busy) return;
    busy_ = busy;
    emit busyChanged(busy);
}
