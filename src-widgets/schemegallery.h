#pragma once

#include <QListView>

class QStandardItemModel;

/*
 * The colour schemes as a grid of cards, each a small terminal in that
 * scheme's colours: its background, a line of text in its foreground, and
 * its sixteen colours as swatches. Clicking one chooses it.
 */
class SchemeGallery : public QListView
{
    Q_OBJECT

public:
    explicit SchemeGallery(QWidget *parent = nullptr);

    /* Fill (or refill) it with these schemes, by name. */
    void setSchemes(const QStringList &names);
    /* Show `name` as the chosen one, without emitting chosen(). A full
     * path is matched by its basename. */
    void setCurrent(const QString &name);
    QString current() const;
    /* Show the cards with minimum contrast's colours (Settings). */
    void setMinimumContrast(double ratio);

    QSize sizeHint() const override;

signals:
    void chosen(const QString &name);
    /* A file dropped on it, to import (SettingsDialog). */
    void fileDropped(const QString &path);

protected:
    void changeEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QStandardItemModel *m_model;
    QStringList m_names;
    bool m_quiet = false;
    double m_minimumContrast = 1.0;
};
