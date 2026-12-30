#ifndef OPENRTXUV390TEST_HH
#define OPENRTXUV390TEST_HH

#include "libdmrconfigtest.hh"

class OpenRTXUV390Test : public UnitTestBase
{
  Q_OBJECT

public:
  explicit OpenRTXUV390Test(QObject *parent = nullptr);

private slots:
  void testRadioCompatibility();
  void testWritableAreas();
  void testBasicConfigEncoding();
  void testM17RoundTrip();
  void testSkipUnsupportedChannelMode();
  void testIgnoreStaleReferences();
  void testRTXCRoundTrip();
  void testRTXCInvalidFallsBackToTyT();
  void testMD3x0Codeplug();
  void testLegacyCleanupPlan();
  void testDeviceMemory();
  /** The M17 destination of a channel saved on the radio survives reading and writing. */
  void testDeviceMemoryDestination_data();
  void testDeviceMemoryDestination();
  void testLastHeard();
  void testLimits();
};

#endif // OPENRTXUV390TEST_HH
