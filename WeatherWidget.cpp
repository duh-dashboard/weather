// Copyright (C) 2026 Sean Moon
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "WeatherWidget.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

// ── WeatherDisplay ────────────────────────────────────────────────────────────
// Self-contained widget. Geocodes the city name via Open-Meteo's geocoding API,
// caches the coordinates, then fetches current conditions from the forecast API.
// Both APIs are free and require no API key.

class WeatherDisplay : public QWidget {
    Q_OBJECT

public:
    explicit WeatherDisplay(const QString& city, double lat, double lon,
                            bool hasCoords, QWidget* parent = nullptr)
        : QWidget(parent), city_(city), lat_(lat), lon_(lon), hasCoords_(hasCoords) {
        network_ = new QNetworkAccessManager(this);
        setupUi();

        if (hasCoords_) {
            fetchWeather();
        } else {
            fetchGeocode();
        }

        auto* timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &WeatherDisplay::fetchWeather);
        timer->start(10 * 60 * 1000);  // refresh every 10 minutes
    }

    QString city()      const { return city_; }
    double  latitude()  const { return lat_;  }
    double  longitude() const { return lon_;  }
    bool    hasCoords() const { return hasCoords_; }

signals:
    void locationResolved(const QString& city, double lat, double lon);

private:
    // ── UI setup ──────────────────────────────────────────────────────────────
    void setupUi() {
        setStyleSheet(
            "QWidget { background: transparent; }"
            "QLineEdit {"
            "  background: #15151f; color: #c8cee8;"
            "  border: 1px solid #3a3a5c; border-radius: 6px; padding: 3px 8px;"
            "}"
            "QLineEdit:focus { border-color: #4a7ae0; }"
            "QPushButton {"
            "  background: transparent; color: #707090;"
            "  border: none; border-radius: 5px; font-size: 16px; padding: 2px 6px;"
            "}"
            "QPushButton:hover { background: #2d2d4a; color: #c8cee8; }");

        auto* vbox = new QVBoxLayout(this);
        vbox->setContentsMargins(8, 8, 8, 8);
        vbox->setSpacing(8);

        // City input row
        auto* topRow = new QHBoxLayout();
        topRow->setSpacing(6);
        cityInput_ = new QLineEdit(city_, this);
        cityInput_->setPlaceholderText("Enter city...");
        refreshBtn_ = new QPushButton("\u21bb", this);  // ↻
        refreshBtn_->setFixedWidth(28);
        topRow->addWidget(cityInput_, 1);
        topRow->addWidget(refreshBtn_);
        vbox->addLayout(topRow);

        iconLabel_ = new QLabel(this);
        iconLabel_->setAlignment(Qt::AlignCenter);
        iconLabel_->setStyleSheet("QLabel { font-size: 42px; }");
        vbox->addWidget(iconLabel_);

        tempLabel_ = new QLabel(this);
        tempLabel_->setAlignment(Qt::AlignCenter);
        tempLabel_->setStyleSheet(
            "QLabel { font-size: 30px; font-weight: 700; color: #e0e4ff; }");
        vbox->addWidget(tempLabel_);

        descLabel_ = new QLabel(this);
        descLabel_->setAlignment(Qt::AlignCenter);
        descLabel_->setStyleSheet("QLabel { font-size: 13px; color: #a0a8d0; }");
        vbox->addWidget(descLabel_);

        detailLabel_ = new QLabel(this);
        detailLabel_->setAlignment(Qt::AlignCenter);
        detailLabel_->setWordWrap(true);
        detailLabel_->setStyleSheet("QLabel { font-size: 11px; color: #606080; }");
        vbox->addWidget(detailLabel_);

        vbox->addStretch();

        showLoading();

        connect(refreshBtn_, &QPushButton::clicked, this, [this]() {
            QString entered = cityInput_->text().trimmed();
            if (entered.isEmpty()) return;
            if (entered != city_) {
                city_ = entered;
                hasCoords_ = false;  // force re-geocode for new city
            }
            hasCoords_ ? fetchWeather() : fetchGeocode();
        });
        connect(cityInput_, &QLineEdit::returnPressed, refreshBtn_, &QPushButton::click);
    }

    // ── Step 1: geocode city name → lat/lon ───────────────────────────────────
    void fetchGeocode() {
        showLoading();

        QUrl url("https://geocoding-api.open-meteo.com/v1/search");
        QUrlQuery q;
        q.addQueryItem("name", city_);
        q.addQueryItem("count", "1");
        q.addQueryItem("language", "en");
        q.addQueryItem("format", "json");
        url.setQuery(q);

        auto* reply = network_->get(QNetworkRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                showError("City not found");
                return;
            }
            parseGeocode(reply->readAll());
        });
    }

    void parseGeocode(const QByteArray& raw) {
        const auto doc = QJsonDocument::fromJson(raw);
        const auto results = doc.object()["results"].toArray();
        if (results.isEmpty()) {
            showError("City not found");
            return;
        }
        const auto loc = results.first().toObject();
        lat_ = loc["latitude"].toDouble();
        lon_ = loc["longitude"].toDouble();
        // Use the resolved name for display (e.g. "London, GB")
        QString resolvedCity = loc["name"].toString();
        QString countryCode  = loc["country_code"].toString();
        if (!countryCode.isEmpty())
            resolvedCity += ", " + countryCode;
        city_ = resolvedCity;
        cityInput_->setText(city_);
        hasCoords_ = true;

        emit locationResolved(city_, lat_, lon_);
        fetchWeather();
    }

    // ── Step 2: fetch current conditions with lat/lon ─────────────────────────
    void fetchWeather() {
        if (!hasCoords_) { fetchGeocode(); return; }

        QUrl url("https://api.open-meteo.com/v1/forecast");
        QUrlQuery q;
        q.addQueryItem("latitude",  QString::number(lat_,  'f', 4));
        q.addQueryItem("longitude", QString::number(lon_,  'f', 4));
        q.addQueryItem("current",
            "temperature_2m,relative_humidity_2m,"
            "apparent_temperature,weather_code,wind_speed_10m");
        q.addQueryItem("wind_speed_unit", "kmh");
        q.addQueryItem("timezone", "auto");
        url.setQuery(q);

        auto* reply = network_->get(QNetworkRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                showError("Failed to load weather");
                return;
            }
            parseWeather(reply->readAll());
        });
    }

    void parseWeather(const QByteArray& raw) {
        const auto doc = QJsonDocument::fromJson(raw);
        if (doc.isNull()) { showError("Invalid response"); return; }

        const auto cur = doc.object()["current"].toObject();
        double tempC      = cur["temperature_2m"].toDouble();
        double feelsLikeC = cur["apparent_temperature"].toDouble();
        int    humidity   = qRound(cur["relative_humidity_2m"].toDouble());
        double windKmph   = cur["wind_speed_10m"].toDouble();
        int    code       = cur["weather_code"].toInt();

        int tempF      = qRound(tempC      * 9.0 / 5.0 + 32.0);
        int feelsLikeF = qRound(feelsLikeC * 9.0 / 5.0 + 32.0);

        iconLabel_->setText(wmoEmoji(code));
        tempLabel_->setText(QString("%1\u00b0C  /  %2\u00b0F")
                                .arg(qRound(tempC)).arg(tempF));
        descLabel_->setText(wmoDescription(code));
        detailLabel_->setText(
            QString("Feels like %1\u00b0C (%2\u00b0F)   \u2022   "
                    "\U0001f4a7 %3%   \u2022   \U0001f4a8 %4 km/h")
                .arg(qRound(feelsLikeC)).arg(feelsLikeF)
                .arg(humidity)
                .arg(qRound(windKmph)));
    }

    // ── State helpers ─────────────────────────────────────────────────────────
    void showLoading() {
        iconLabel_->setText("\u23f3");
        tempLabel_->setText("--\u00b0");
        descLabel_->setText("Loading...");
        detailLabel_->clear();
    }

    void showError(const QString& msg) {
        iconLabel_->setText("\u26a0\ufe0f");
        tempLabel_->setText("--\u00b0");
        descLabel_->setText(msg);
        detailLabel_->clear();
    }

    // ── WMO weather code mappings ─────────────────────────────────────────────
    // https://open-meteo.com/en/docs — WMO Weather interpretation codes
    static QString wmoEmoji(int code) {
        switch (code) {
            case 0:            return "\u2600\ufe0f";         // ☀️  Clear sky
            case 1:            return "\U0001f324\ufe0f";     // 🌤  Mainly clear
            case 2:            return "\u26c5";               // ⛅  Partly cloudy
            case 3:            return "\u2601\ufe0f";         // ☁️  Overcast
            case 45: case 48:  return "\U0001f32b\ufe0f";     // 🌫️  Fog
            case 51: case 53: case 55:
            case 56: case 57:  return "\U0001f326\ufe0f";     // 🌦️  Drizzle
            case 61: case 63: case 65:
            case 66: case 67:  return "\U0001f327\ufe0f";     // 🌧️  Rain
            case 71: case 73: case 75:
            case 77:           return "\U0001f328\ufe0f";     // 🌨️  Snow
            case 80: case 81: case 82: return "\U0001f326\ufe0f"; // 🌦️ Showers
            case 85: case 86:  return "\U0001f328\ufe0f";     // 🌨️  Snow showers
            case 95:           return "\u26c8\ufe0f";         // ⛈️  Thunderstorm
            case 96: case 99:  return "\u26c8\ufe0f";         // ⛈️  Thunderstorm+hail
            default:           return "\U0001f321\ufe0f";     // 🌡️  Unknown
        }
    }

    static QString wmoDescription(int code) {
        switch (code) {
            case 0:  return "Clear sky";
            case 1:  return "Mainly clear";
            case 2:  return "Partly cloudy";
            case 3:  return "Overcast";
            case 45: return "Foggy";
            case 48: return "Icy fog";
            case 51: return "Light drizzle";
            case 53: return "Drizzle";
            case 55: return "Heavy drizzle";
            case 56: return "Light freezing drizzle";
            case 57: return "Heavy freezing drizzle";
            case 61: return "Light rain";
            case 63: return "Rain";
            case 65: return "Heavy rain";
            case 66: return "Light freezing rain";
            case 67: return "Heavy freezing rain";
            case 71: return "Light snow";
            case 73: return "Snow";
            case 75: return "Heavy snow";
            case 77: return "Snow grains";
            case 80: return "Light showers";
            case 81: return "Showers";
            case 82: return "Heavy showers";
            case 85: return "Light snow showers";
            case 86: return "Heavy snow showers";
            case 95: return "Thunderstorm";
            case 96: return "Thunderstorm with hail";
            case 99: return "Thunderstorm with heavy hail";
            default: return "Unknown";
        }
    }

    QNetworkAccessManager* network_;
    QString city_;
    double  lat_;
    double  lon_;
    bool    hasCoords_;

    QLabel*      iconLabel_;
    QLabel*      tempLabel_;
    QLabel*      descLabel_;
    QLabel*      detailLabel_;
    QLineEdit*   cityInput_;
    QPushButton* refreshBtn_;
};

#include "WeatherWidget.moc"

// ── WeatherWidget (IWidget plugin) ────────────────────────────────────────────

WeatherWidget::WeatherWidget(QObject* parent) : QObject(parent) {}

void WeatherWidget::initialize(dashboard::WidgetContext* /*context*/) {}

QWidget* WeatherWidget::createWidget(QWidget* parent) {
    auto* display = new WeatherDisplay(city_, lat_, lon_, hasCoords_, parent);
    connect(display, &WeatherDisplay::locationResolved, this,
            [this](const QString& city, double lat, double lon) {
                city_      = city;
                lat_       = lat;
                lon_       = lon;
                hasCoords_ = true;
            });
    return display;
}

QJsonObject WeatherWidget::serialize() const {
    return {
        {"city",      city_},
        {"latitude",  lat_},
        {"longitude", lon_},
        {"hasCoords", hasCoords_},
    };
}

void WeatherWidget::deserialize(const QJsonObject& data) {
    city_      = data["city"].toString("London");
    lat_       = data["latitude"].toDouble(51.5085);
    lon_       = data["longitude"].toDouble(-0.1257);
    hasCoords_ = data["hasCoords"].toBool(false);
}

dashboard::WidgetMetadata WeatherWidget::metadata() const {
    return {
        .name        = "Weather",
        .version     = "1.0.0",
        .author      = "Dashboard",
        .description = "Current weather conditions for any city",
        .minSize     = QSize(200, 240),
        .maxSize     = QSize(400, 480),
        .defaultSize = QSize(240, 300),
    };
}
