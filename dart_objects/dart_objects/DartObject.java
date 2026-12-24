package dart_objects;

public class DartObject {

    public DartObject() {}

    public DartObject get() {
        return this;
    }

    public DartString dartToString() {
        return new DartString("Instance of '" + getClass().getSimpleName() + "'");
    }

    public DartInt dartHashCode() {
        return new DartInt(this.hashCode());
    }

    @Override
    public String toString() {
        return dartToString().getValue();
    }

    //операторы
    // я дединсайд я мертв внутри
    public DartBool equal(DartObject other) {
        return new DartBool(this == other);
    }


    public static DartBool equalValue(DartObject left, DartObject right) {
        if (left == null || right == null)
            return new DartBool(left == right);

        return left.equal(right);
    }

    public static DartBool notEqualValue(DartObject left, DartObject right) {
        return new DartBool(!equalValue(left,right).getValue());
    }

    public static DartObject castToNull(DartObject value) {
        if (value != null)
            throw new ClassCastException();

        return null;
    }
}
