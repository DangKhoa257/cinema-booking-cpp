#include "v2_session.h"
#include "v2_window.h"

#include <QApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <stdexcept>
#include <iostream>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

QByteArray contents(const QString& path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "open saved file");
    return file.readAll();
}

void makeEveryShowHistorical(const QString& path) {
    const QByteArray saved = contents(path);
    QList<QByteArray> lines = saved.split('\n');
    QDate firstDate;
    int count = 0;
    for (QByteArray& line : lines) {
        QList<QByteArray> fields = line.split('|');
        if (fields.size() != 7 || fields[0] != "S") continue;
        const QDate start = QDate::fromString(QString::fromUtf8(fields[4].left(10)), "yyyy-MM-dd");
        const QDate end = QDate::fromString(QString::fromUtf8(fields[5].left(10)), "yyyy-MM-dd");
        require(start.isValid() && end.isValid(), "valid saved showtime date");
        if (!firstDate.isValid()) firstDate = start;
        fields[4].replace(0, 10, QDate(2025, 10, 1).addDays(firstDate.daysTo(start))
                                  .toString("yyyy-MM-dd").toUtf8());
        fields[5].replace(0, 10, QDate(2025, 10, 1).addDays(firstDate.daysTo(end))
                                  .toString("yyyy-MM-dd").toUtf8());
        line = fields.join('|');
        ++count;
    }
    require(count == 32, "all demo showtimes made historical");
    // Một suất lịch sử do người dùng thêm có ID cao hơn template demo.
    if (!lines.isEmpty() && lines.back().isEmpty()) lines.removeLast();
    lines.append("S|900|101|101|2025-10-03 10:00|2025-10-03 12:15|70000");
    QFile file(path);
    require(file.open(QIODevice::WriteOnly | QIODevice::Truncate), "write historical fixture");
    const QByteArray historical = lines.join('\n') + '\n';
    require(file.write(historical) == historical.size(), "write full historical fixture");
}

V2Session sessionAt(const QString& directory) {
    return V2Session(QString::fromUtf8(MOVIE_DATA_FILE),
                     QString::fromUtf8(CINEMA_DATA_FILE), directory);
}

const Showtime* newFirstShow(const V2Session& session) {
    for (const Showtime& show : session.cinema().schedule().getShowtimes())
        if (show.getId() > 900 && show.getMovieId() == 101 && show.getRoomId() == 101)
            return &show;
    return nullptr;
}
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    try {
        require(argc == 3, "mode and data directory required");
        const QString mode = QString::fromLocal8Bit(argv[1]);
        const QString directory = QString::fromLocal8Bit(argv[2]);
        const QString cinemaPath = QDir(directory).filePath("cinema_v2.txt");
        if (mode == "seed") {
            V2Session session = sessionAt(directory);
            require(session.ready() && session.orders().empty(), "fresh demo session");
            QString code;
            require(session.checkout(1, {"A1"}, std::vector<int>(5, 0), "",
                                     "Khách lịch sử", "0901234567", "old@example.com",
                                     false, code) && session.pay(code) && session.save(),
                    "save paid historical ticket and order");
            makeEveryShowHistorical(cinemaPath);
            std::cout << "Created expired saved schedule\n";
        } else if (mode == "refresh") {
            const QByteArray originalCinema = contents(cinemaPath);
            const QByteArray originalOrders = contents(QDir(directory).filePath("orders.json"));
            V2Session session = sessionAt(directory);
            const Showtime* old = session.cinema().schedule().findShowtime(1);
            const Showtime* custom = session.cinema().schedule().findShowtime(900);
            const Showtime* fresh = newFirstShow(session);
            require(session.ready() && !session.hasDamagedSave() &&
                    session.orders().size() == 1 && session.tickets().size() == 1 &&
                    old && old->getStartTime() == "2025-10-01 10:00" && custom &&
                    custom->getStartTime() == "2025-10-03 10:00" &&
                    session.seatStatus(1, "A1") == SeatStatus::Booked,
                    "historical order, ticket, seat and showtime preserved");
            require(fresh && fresh->getId() == 901 &&
                    session.cinema().isBookable(fresh->getId()) &&
                    session.cinema().schedule().getShowtimes().size() == 65,
                    "new future demo showtimes have distinct IDs");
            require(!session.dirty() && contents(cinemaPath) == originalCinema &&
                    contents(QDir(directory).filePath("orders.json")) == originalOrders,
                    "opening an expired save does not write user files");
            V2Window window(QString::fromUtf8(MOVIE_DATA_FILE),
                            QString::fromUtf8(CINEMA_DATA_FILE),
                            QString::fromUtf8(ASSET_DIRECTORY), directory);
            auto* movieButton = window.findChild<QPushButton*>("movie-101");
            require(movieButton, "movie card exists");
            movieButton->click();
            require(window.findChild<QPushButton*>(QString("showtime-%1").arg(fresh->getId())),
                    "movie page offers the refreshed showtime");
            QString code;
            require(session.checkout(fresh->getId(), {"A1"}, std::vector<int>(5, 0), "",
                                     "Khách mới", "0901234568", "new@example.com",
                                     false, code) && session.save(),
                    "book and save refreshed showtime");
            std::cout << "Refreshed demo schedule without changing saved history\n";
        } else if (mode == "reopen") {
            const QByteArray saved = contents(cinemaPath);
            V2Session session = sessionAt(directory);
            const Showtime* old = session.cinema().schedule().findShowtime(1);
            const Showtime* custom = session.cinema().schedule().findShowtime(900);
            const Showtime* fresh = newFirstShow(session);
            require(session.ready() && session.orders().size() == 2 &&
                    session.tickets().size() == 2 && old &&
                    old->getStartTime() == "2025-10-01 10:00" && custom &&
                    custom->getStartTime() == "2025-10-03 10:00" && fresh &&
                    session.cinema().isBookable(fresh->getId()) &&
                    session.cinema().schedule().getShowtimes().size() == 65 &&
                    session.seatStatus(1, "A1") == SeatStatus::Booked &&
                    session.seatStatus(fresh->getId(), "A1") == SeatStatus::Held,
                    "old and new orders restore in a separate process");
            require(!session.dirty() && contents(cinemaPath) == saved,
                    "valid future saved schedule is not regenerated");
            std::cout << "Reopened historical and new bookings\n";
        } else {
            throw std::runtime_error("unknown mode");
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
