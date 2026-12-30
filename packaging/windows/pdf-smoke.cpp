// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/annotations.h"
#include "core/document.h"
#include "core/page.h"
#include "settings_core.h"
#include <QApplication>
#include <QMimeDatabase>
#include <QTemporaryDir>
#include <QUrl>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Okular::SettingsCore::instance(QStringLiteral("pdf-smoke"));
    QTemporaryDir temp;
    const QString output = temp.filePath(QStringLiteral("annotated.pdf"));
    const auto pdf = QMimeDatabase().mimeTypeForName(QStringLiteral("application/pdf"));
    Okular::Document doc(nullptr);
    if (!temp.isValid() || doc.openDocument(app.arguments().at(1), QUrl(), pdf) != Okular::Document::OpenSuccess || doc.pages() < 2) {
        return 1;
    }

    auto *ink = new Okular::InkAnnotation;
    ink->setInkPaths({{{0.2, 0.2}, {0.3, 0.4}, {0.5, 0.3}}});
    ink->setBoundingRectangle({0.19, 0.19, 0.51, 0.41});
    ink->style().setColor(Qt::blue);
    ink->style().setWidth(3);
    doc.addPageAnnotation(0, ink);
    if (!doc.page(0)->annotations().contains(ink)) {
        return 2;
    }
    doc.removePageAnnotation(0, ink);
    if (doc.page(0)->annotations().contains(ink)) {
        return 3;
    }
    doc.undo();
    if (!doc.page(0)->annotations().contains(ink)) {
        return 4;
    }

    QString error;
    if (!doc.saveChanges(output, &error)) {
        return 5;
    }
    doc.closeDocument();
    Okular::Document reopened(nullptr);
    if (reopened.openDocument(output, QUrl(), pdf) != Okular::Document::OpenSuccess) {
        return 6;
    }
    for (const auto *annotation : reopened.page(0)->annotations()) {
        if (annotation->subType() == Okular::Annotation::AInk) {
            const auto paths = static_cast<const Okular::InkAnnotation *>(annotation)->inkPaths();
            if (paths.size() == 1 && paths.first().size() == 3) {
                return 0;
            }
        }
    }
    return 7;
}
