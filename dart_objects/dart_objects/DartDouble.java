package dart_objects;

public class DartDouble extends DartNum {

    private double value;

    public static final double infinity = Double.POSITIVE_INFINITY;
    public static final double negativeInfinity = Double.NEGATIVE_INFINITY;
    public static final double maxFinite = Double.MAX_VALUE;
    public static final double minPositive = Double.MIN_VALUE;
    public static final double nan = Double.NaN;

    public DartDouble(double value) {
        this.value = value;
    }


    @Override
    public void set(DartNum value) {
        this.value = value.doubleValue();
    }

    public void set(long value) {
        this.value = value;
    }

    public void set(double value) {
        this.value = value;
    }


    @Override
    public DartDouble toDouble() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Double.toString(value));
    }




    @Override
    double doubleValue() {
        return value;
    }
}
