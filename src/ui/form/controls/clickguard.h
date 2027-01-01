#ifndef CLICKGUARD_H
#define CLICKGUARD_H

#include <QApplication>
#include <QElapsedTimer>

// Ignores a click just after the controls are replaced or moved under the cursor: it's of
// the former ones, e.g. the double click's second one
class ClickGuard
{
public:
    bool isActive() const
    {
        return m_timer.isValid() && !m_timer.hasExpired(QApplication::doubleClickInterval());
    }

    void start() { m_timer.start(); }

private:
    QElapsedTimer m_timer;
};

#endif // CLICKGUARD_H
