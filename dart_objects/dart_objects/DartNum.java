package dart_objects;

import java.math.BigDecimal;
import java.util.Objects;

public abstract class DartNum extends DartObject {

    public DartNum() {}

    abstract double doubleValue();

    public abstract void set(DartNum value);
    public abstract void set(long value);
    public abstract void set(double value);


    public DartInt toInt() {
        double value = doubleValue();
        if (Double.isNaN(value) || Double.isInfinite(value))
            throw new IllegalArgumentException("Unsupported operation: Infinity or NaN toInt");

        return new DartInt((long) value);
    }

    public DartDouble toDouble() {
        return new DartDouble(doubleValue());
    }

    public DartNum abs() {
        if (this instanceof DartInt)
            return new DartInt(Math.abs(asLong()));

        return new DartDouble(Math.abs(doubleValue()));
    }


    public DartInt compareTo(DartNum other) {
        double compare = compareForOperator(other);

        if(Double.isNaN(compare) || compare == 0.0)
            return new DartInt(Double.compare(doubleValue(), other.doubleValue()));

        return new DartInt((long) compare);
    }


    @Override
    public DartString dartToString() {
        if (this instanceof DartInt)
            return new DartString(Long.toString(asLong()));

        return new DartString(Double.toString(doubleValue()));
    }

    // геттеры
    @Override
    public DartInt dartHashCode() {
        if (this instanceof DartInt)
            return new DartInt(Objects.hash(asLong()));

        return new DartInt(Objects.hash(doubleValue()));
    }

    public DartBool isFinite() {
        return new DartBool(!isInfinite().getValue() && !isNaN().getValue());
    }

    public DartBool isInfinite() {
        return new DartBool(Double.isInfinite(doubleValue()));
    }

    public DartBool isNaN() {
        return new DartBool(Double.isNaN(doubleValue()));
    }

    public DartBool isNegative() {
        return new DartBool((Double.doubleToRawLongBits(doubleValue()) & Long.MIN_VALUE) != 0);
    }





    // Вспомогательные методы для написания семантики

    public DartNum add(DartNum other) {
        if (bothInts(other))
            return new DartInt(asLong() + other.asLong());

        return new DartDouble(doubleValue() + other.doubleValue());
    }

    public DartNum sub(DartNum other) {
        if (bothInts(other))
            return new DartInt(asLong() - other.asLong());

        return new DartDouble(doubleValue() - other.doubleValue());
    }

    public DartNum mul(DartNum other) {
        if (bothInts(other))
            return new DartInt(asLong() * other.asLong());

        return new DartDouble(doubleValue() * other.doubleValue());
    }

    public DartNum div(DartNum other) {
        return new DartDouble(doubleValue() / other.doubleValue());
    }

    public DartNum intDiv(DartNum other) {
        if (bothInts(other))
            return new DartInt(asLong() / other.asLong());

        return div(other).toInt();
    }

    public DartNum mod(DartNum other) {
        if(bothInts(other)) {
            long divisor = other.asLong();
            long remainder = asLong() % divisor;

            if (remainder < 0)
                remainder = divisor < 0 ? remainder - divisor : remainder + divisor;

            return new DartInt(remainder);
        }

        double divisor = other.doubleValue();
        double remainder = doubleValue() % divisor;
        if (remainder == 0.0)
            return new DartDouble(0.0);

        if (remainder < 0.0)
            remainder += Math.abs(divisor);

        return new DartDouble(remainder);
    }

    public DartNum negation() {
        if (this instanceof DartInt)
            return new DartInt(-asLong());

        return new DartDouble(-doubleValue());
    }

    @Override
    public DartBool equal(DartObject other) {
        return new DartBool(other instanceof DartNum && compareForOperator((DartNum) other) == 0);
    }

    public DartBool less(DartNum other) {
        return new DartBool(compareForOperator(other) < 0);
    }

    public DartBool lessOrEqual(DartNum other) {
        return new DartBool(compareForOperator(other) <= 0);
    }

    public DartBool great(DartNum other) {
        return new DartBool(compareForOperator(other) > 0);
    }

    public DartBool greatOrEqual(DartNum other) {
        return new DartBool(compareForOperator(other) >= 0);
    }



    // вспомогательные методы

    private double compareForOperator(DartNum other) {
        if (bothInts(other)) {
            long leftNumber = asLong();
            long rightNumber = other.asLong();

            if (leftNumber < rightNumber)
                return -1L;
            else if (leftNumber > rightNumber)
                return 1L;

            return 0L;
        }

        double leftNumber = doubleValue();
        double rightNumber = other.doubleValue();

         if (Double.isNaN(leftNumber) || Double.isNaN(rightNumber))
              return Double.NaN;

        if (!Double.isInfinite(leftNumber) && !Double.isInfinite(rightNumber)) {
            if (this instanceof DartInt)
                return BigDecimal.valueOf(asLong()).compareTo(new BigDecimal(rightNumber));
            if (other instanceof DartInt)
                return new BigDecimal(leftNumber).compareTo(BigDecimal.valueOf(other.asLong()));
        }

        if (leftNumber < rightNumber)
            return -1L;
        else if (leftNumber > rightNumber)
            return 1L;

        return 0L;
    }


    private boolean bothInts(DartNum other) {
        return this instanceof DartInt && other instanceof DartInt;
    }

    private long asLong() {
        return ((DartInt) this).longValue();
    }
}
