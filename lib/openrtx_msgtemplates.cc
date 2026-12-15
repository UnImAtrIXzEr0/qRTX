#include "openrtx_msgtemplates.hh"
#include "openrtx_devmem.hh"
#include "config.hh"
#include "smsextension.hh"
#include "logger.hh"
#include <QtEndian>
#include <cstring>

// Offsets in the record
static constexpr int OffsetCRC   = 2;
static constexpr int OffsetCount = 4;
static constexpr int OffsetText  = 5;
static constexpr int RecordSize  = OffsetText
    + int(OpenRTXMessageTemplates::Max*OpenRTXMessageTemplates::Length);


bool
OpenRTXMessageTemplates::isValid(const QByteArray &area) {
  if (area.size() < RecordSize)
    return false;
  const uint8_t *ptr = reinterpret_cast<const uint8_t *>(area.constData());
  uint8_t count = ptr[OffsetCount];
  return (Magic == qFromLittleEndian<uint16_t>(ptr))
      && (count > 0) && (count <= Max)
      && (qFromLittleEndian<uint16_t>(ptr+OffsetCRC)
          == OpenRTXDeviceMemory::crc(ptr+OffsetCount, RecordSize-OffsetCount));
}


int
OpenRTXMessageTemplates::decode(const QByteArray &area, Config *config, const ErrorStack &err) {
  Q_UNUSED(err);
  if (! isValid(area))
    return -1;

  const uint8_t *ptr = reinterpret_cast<const uint8_t *>(area.constData());
  unsigned int count = ptr[OffsetCount];
  SMSTemplates *list = config->smsExtension()->smsTemplates();
  list->clear();
  for (unsigned int i=0; i<count; i++) {
    const char *text = reinterpret_cast<const char *>(ptr + OffsetText + i*Length);
    auto tmpl = new SMSTemplate();
    tmpl->setName(QString("Template %1").arg(i+1));
    tmpl->setMessage(QString::fromLatin1(text, int(strnlen(text, Length-1))));
    list->add(tmpl);
  }
  logDebug() << "Read " << count << " message templates from the radio.";
  return int(count);
}


bool
OpenRTXMessageTemplates::encode(const Config *config, QByteArray &area, const ErrorStack &err) {
  area = QByteArray(AreaSize, '\xff');
  SMSTemplates *list = config->smsExtension()->smsTemplates();
  unsigned int count = list->count();
  if (0 == count)
    return true;
  if (count > Max) {
    errMsg(err) << "The radio holds at most " << Max << " message templates, the configuration has "
                << count << ".";
    return false;
  }

  memset(area.data(), 0, RecordSize);
  uint8_t *ptr = reinterpret_cast<uint8_t *>(area.data());
  qToLittleEndian<uint16_t>(Magic, ptr);
  ptr[OffsetCount] = uint8_t(count);
  for (unsigned int i=0; i<count; i++) {
    QByteArray text = toRadioText(list->message(i)->message()).toLatin1();
    memcpy(ptr + OffsetText + i*Length, text.constData(), text.size());
  }
  qToLittleEndian<uint16_t>(OpenRTXDeviceMemory::crc(ptr+OffsetCount, RecordSize-OffsetCount),
                            ptr+OffsetCRC);
  return true;
}


QString
OpenRTXMessageTemplates::toRadioText(const QString &text) {
  QString out;
  for (QChar c: text) {
    switch (c.unicode()) {
    case 0x00e4: out += "ae"; break;
    case 0x00f6: out += "oe"; break;
    case 0x00fc: out += "ue"; break;
    case 0x00c4: out += "Ae"; break;
    case 0x00d6: out += "Oe"; break;
    case 0x00dc: out += "Ue"; break;
    case 0x00df: out += "ss"; break;
    default:
      if ((c.unicode() >= 0x20) && (c.unicode() <= 0x7e))
        out += c;
      else if (c.unicode() < 0x20)
        out += ' ';
      else
        out += '?';
    }
  }
  return out.left(int(Length) - 1);
}
