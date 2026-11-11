#ifndef QLOG_CORE_XMLTEXT_H
#define QLOG_CORE_XMLTEXT_H

#include <QString>
#include <QVector>

class XmlText
{
public:
    struct InvalidCharacter
    {
        // QString offsets are zero-based UTF-16 units; displayed positions count Unicode characters from one.
        QString::size_type offset;
        QString::size_type position;
        ushort code;
    };

    // Shared by export and audit. Keep this hot path inline without logging or allocations.
    static bool isInvalidCharacter(const QChar *text, QString::size_type index, QString::size_type size)
    {
        const ushort code = text[index].unicode();
        return (code < 0x20 && code != 0x09 && code != 0x0a && code != 0x0d)
            || code == 0xfffe || code == 0xffff
            || (QChar::isHighSurrogate(code) && (index + 1 == size || !text[index + 1].isLowSurrogate()))
            || (QChar::isLowSurrogate(code) && (index == 0 || !text[index - 1].isHighSurrogate()));
    }

    static bool hasInvalidCharacters(const QString &value)
    {
        const QChar *text = value.constData();
        const QString::size_type size = value.size();
        for ( QString::size_type index = 0; index < size; ++index )
            if ( isInvalidCharacter(text, index, size) )
                return true;
        return false;
    }

    static QVector<InvalidCharacter> invalidCharacters(const QString &value)
    {
        QVector<InvalidCharacter> result;
        const QChar *text = value.constData();
        const QString::size_type size = value.size();
        QString::size_type position = 1;
        for ( QString::size_type index = 0; index < size; ++index, ++position )
        {
            if ( isInvalidCharacter(text, index, size) )
                result.append(InvalidCharacter{index, position, text[index].unicode()});
            else if ( text[index].isHighSurrogate() )
                ++index;
        }
        return result;
    }

    // Export omits invalid characters; repairs pass a space to preserve word boundaries.
    static QString safeText(const QString &value, QChar replacement = QChar())
    {
        QString result(value);
        const QChar *source = value.constData();
        QChar *destination = nullptr;
        QString::size_type length = 0;
        for ( QString::size_type index = 0; index < value.size(); ++index )
        {
            // Test the original neighbours: removing controls must not create a surrogate pair.
            if ( isInvalidCharacter(source, index, value.size()) )
            {
                if ( !destination )
                    destination = result.data();
                if ( !replacement.isNull() )
                    destination[length++] = replacement;
            }
            else
            {
                if ( destination )
                    destination[length] = source[index];
                ++length;
            }
        }
        if ( destination )
            result.truncate(length);
        return result;
    }
};

#endif
