#ifndef MPU6050_LIB_H
#define MPU6050_LIB_H

#include <Wire.h>
#include <math.h>

// Registros MPU6050
#define MPU6050_RA_XG_OFFS_TC       0x00
#define MPU6050_RA_YG_OFFS_TC       0x01
#define MPU6050_RA_ZG_OFFS_TC       0x02
#define MPU6050_RA_X_FINE_GAIN      0x03
#define MPU6050_RA_Y_FINE_GAIN      0x04
#define MPU6050_RA_Z_FINE_GAIN      0x05
#define MPU6050_RA_XA_OFFS_H        0x06
#define MPU6050_RA_XA_OFFS_L_TC     0x07
#define MPU6050_RA_YA_OFFS_H        0x08
#define MPU6050_RA_YA_OFFS_L_TC     0x09
#define MPU6050_RA_ZA_OFFS_H        0x0A
#define MPU6050_RA_ZA_OFFS_L_TC     0x0B
#define MPU6050_RA_SELF_TEST_X      0x0D
#define MPU6050_RA_SELF_TEST_Y      0x0E
#define MPU6050_RA_SELF_TEST_Z      0x0F
#define MPU6050_RA_SELF_TEST_A      0x10
#define MPU6050_RA_XG_OFFS_USRH     0x13
#define MPU6050_RA_XG_OFFS_USRL     0x14
#define MPU6050_RA_YG_OFFS_USRH     0x15
#define MPU6050_RA_YG_OFFS_USRL     0x16
#define MPU6050_RA_ZG_OFFS_USRH     0x17
#define MPU6050_RA_ZG_OFFS_USRL     0x18
#define MPU6050_RA_SMPLRT_DIV       0x19
#define MPU6050_RA_CONFIG           0x1A
#define MPU6050_RA_GYRO_CONFIG      0x1B
#define MPU6050_RA_ACCEL_CONFIG     0x1C
#define MPU6050_RA_FIFO_EN          0x23
#define MPU6050_RA_I2C_MST_CTRL     0x24
#define MPU6050_RA_I2C_SLV0_ADDR    0x25
#define MPU6050_RA_I2C_SLV0_REG     0x26
#define MPU6050_RA_I2C_SLV0_CTRL    0x27
#define MPU6050_RA_INT_PIN_CFG      0x37
#define MPU6050_RA_INT_ENABLE       0x38
#define MPU6050_RA_INT_STATUS       0x3A
#define MPU6050_RA_ACCEL_XOUT_H     0x3B
#define MPU6050_RA_ACCEL_XOUT_L     0x3C
#define MPU6050_RA_ACCEL_YOUT_H     0x3D
#define MPU6050_RA_ACCEL_YOUT_L     0x3E
#define MPU6050_RA_ACCEL_ZOUT_H     0x3F
#define MPU6050_RA_ACCEL_ZOUT_L     0x40
#define MPU6050_RA_TEMP_OUT_H       0x41
#define MPU6050_RA_TEMP_OUT_L       0x42
#define MPU6050_RA_GYRO_XOUT_H      0x43
#define MPU6050_RA_GYRO_XOUT_L      0x44
#define MPU6050_RA_GYRO_YOUT_H      0x45
#define MPU6050_RA_GYRO_YOUT_L      0x46
#define MPU6050_RA_GYRO_ZOUT_H      0x47
#define MPU6050_RA_GYRO_ZOUT_L      0x48
#define MPU6050_RA_USER_CTRL        0x6A
#define MPU6050_RA_PWR_MGMT_1       0x6B
#define MPU6050_RA_PWR_MGMT_2       0x6C
#define MPU6050_RA_FIFO_COUNTH      0x72
#define MPU6050_RA_FIFO_COUNTL      0x73
#define MPU6050_RA_FIFO_R_W         0x74
#define MPU6050_RA_WHO_AM_I         0x75

class MPU6050_Lib {
public:
    // Constructor
    MPU6050_Lib();
    
    // Inicialización
    bool begin(uint8_t address = 0x68);
    void setOffsets(int16_t ax, int16_t ay, int16_t az, int16_t gx, int16_t gy, int16_t gz);
    void setGains(float ax_gain, float ay_gain, float az_gain, float gx_gain, float gy_gain, float gz_gain);
    
    // Lectura de datos
    void readSensorData();
    void updateQuaternions();
    void getRollPitchYaw(float &roll, float &pitch, float &yaw);
    
    // Filtro de Mahony
    void MahonyAHRSupdateIMU(float gx, float gy, float gz, float ax, float ay, float az);
    void setSampleFrequency(float freq);
    
    // Calibración
    void runSelfTest(float *destination);
    void calibrate(float *gyroBias, float *accelBias);
    
    // Getters para datos procesados
    float getAccelX() { return axg; }
    float getAccelY() { return ayg; }
    float getAccelZ() { return azg; }
    float getGyroX() { return gxrs; }
    float getGyroY() { return gyrs; }
    float getGyroZ() { return gzrs; }
    float getTemperature();
    void getQuaternions(float &q0_out, float &q1_out, float &q2_out, float &q3_out);
    
    // Configuración
    void setMahonyGains(float kp, float ki);
    void resetFIFO();
    void enableFIFO(bool enable);

private:
    // Comunicación I2C
    void writeByte(uint8_t subAddress, uint8_t data);
    uint8_t readByte(uint8_t subAddress);
    void readBytes(uint8_t subAddress, uint8_t count, uint8_t *dest);
    
    // Variables de calibración
    int16_t ax_offset, ay_offset, az_offset;
    int16_t gx_offset, gy_offset, gz_offset;
    float ax_gain, ay_gain, az_gain;
    float gx_gain, gy_gain, gz_gain;
    
    // Datos crudos
    int16_t AcX, AcY, AcZ, Tmp, GyX, GyY, GyZ;
    
    // Datos procesados
    float axg, ayg, azg;
    float gxrs, gyrs, gzrs;
    
    // Quaterniones y filtro
    volatile float twoKp, twoKi;
    volatile float q0, q1, q2, q3;
    volatile float integralFBx, integralFBy, integralFBz;
    float sampleFreq;
    uint32_t lastUpdate;
    
    uint8_t deviceAddress;
};

#endif