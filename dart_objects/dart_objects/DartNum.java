package dart_objects;

import java.math.BigDecimal;

public abstract class DartNum extends DartObject {

    DartNum() {}

    abstract double doubleValue();

    public DartInt toInt() {
        double value = doubleValue();
        if (Double.isNaN(value) || Double.isInfinite(value))
            throw new IllegalArgumentException("Unsupported operation: Infinity or NaN toInt");

        return new DartInt((long) value);
    }

    public DartDouble toDouble() {
        return new DartDouble(doubleValue());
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

    public DartBool numEqual(DartObject other) {
        return new DartBool(other instanceof DartNum && compare((DartNum) other) == 0);
    }

    public DartBool less(DartNum other) {
        return new DartBool(compare(other) < 0);
    }

    public DartBool lessOrEqual(DartNum other) {
        return  new DartBool(compare(other) <= 0);
    }

    public DartBool great(DartNum other) {
        return  new DartBool(compare(other) > 0);
    }

    public DartBool greatOrEqual(DartNum other) {
        return  new DartBool(compare(other) >= 0);
    }



    // вспомогательные методы

    private boolean bothInts(DartNum other) {
        return this instanceof DartInt && other instanceof DartInt;
    }

    private long asLong() {
        return ((DartInt) this).longValue();
    }

    private double compare(DartNum other) {
        if (bothInts(other)) {
            long leftNumber = asLong();
            long rightNumber = other.asLong();

            if (leftNumber < rightNumber)
                return -1;
            else if (leftNumber > rightNumber)
                return 1;

            return 0;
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
            return -1;
        else if (leftNumber > rightNumber)
            return 1;

        return 0;
    }
}
