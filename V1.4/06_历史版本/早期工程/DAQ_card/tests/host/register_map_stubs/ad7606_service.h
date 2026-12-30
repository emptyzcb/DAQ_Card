#ifndef AD7606_SERVICE_H
#define AD7606_SERVICE_H

typedef struct
{
  int health;
} AD7606_SERVICE_Diagnostics;

void AD7606_SERVICE_GetDiagnostics(AD7606_SERVICE_Diagnostics *diagnostics);

#endif
